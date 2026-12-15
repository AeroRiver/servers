# Servidor de telemetria

Dois canais TCP independentes distribuem medições do PFD e do MFD. Cada canal tem uma porta para a origem e outra para os displays. Uma mensagem válida pode ser retransmitida enquanto a aquisição ainda estiver dentro do prazo. A origem deve fornecer o horário real de aquisição.

[Contrato dos dados](docs/telemetry-contract.md) · [Arquitetura](docs/architecture.md) · [Validação](docs/validation.md) · [Pendências](todo.md)

> **Mudança de compatibilidade.** A primeira conexão deixou de determinar o papel do cliente. As portas dos displays foram mantidas. Os produtores precisam usar as novas entradas e enviar uma linha UTF-8 por objeto. Por padrão o serviço escuta apenas na interface local. Não substituir uma instalação antes de validar as duas pontas.

| Canal | Produtor conecta em | Display conecta em | Cadência de distribuição |
| --- | --- | --- | --- |
| PFD | `12355` | `12345` | 120 Hz |
| MFD | `12356` | `12346` | 50 Hz |

## Compilar e testar

A CI usa Linux, C++17, Make, Python 3.10 ou superior e nlohmann/json 3.11.3. Em Ubuntu 24.04, use `make install-deps` para instalar as dependências C++ e o Python se necessário. Esse alvo usa `sudo`. A compilação comum não instala pacotes.

```sh
make build
make test
make run
```

`make` e `make build` geram `./server`. `make test` usa as quatro portas locais padrão. Execute os testes em um ambiente isolado com essas portas livres e antes de iniciar uma instância manual. `make clean` atua somente nos dois binários gerados pelo Makefile.

## Ensaio local com dados sintéticos

Em outro terminal, com o serviço ativo, inicie um monitor. O argumento `--synced` permite calcular a idade quando o relógio da fonte e o da observação foram verificados. O exemplo usa a mesma máquina para ambos.

```sh
python3 tablets.py --synced pfd
```

Na raiz do projeto, em um terceiro terminal, envie cinco aquisições sintéticas. A cada envio o exemplo cria uma aquisição nova. O servidor mantém o horário ao repetir o quadro.

```sh
python3 - <<'PY'
import json, socket, time
from pathlib import Path

sample = json.loads(Path("tests/fixtures/pfd.json").read_text())
with socket.create_connection(("127.0.0.1", 12355), timeout=3) as peer:
    for _ in range(5):
        sample["sample_time_ms"] = time.time_ns() // 1_000_000
        peer.sendall((json.dumps(sample) + "\n").encode())
        time.sleep(0.2)
PY
```

O monitor deve alternar entre `nova` e `repetida` e terminar com aviso de indisponibilidade e código 1 quando a origem fechar. Para MFD, use `mfd`, `tests/fixtures/mfd.json` e a porta de entrada `12356`. O monitor também aceita `python3 tablets.py HOST PORTA`. A opção `-v` imprime cada JSON, portanto reserve-a para dados sintéticos.

## Configuração

Defina as variáveis de ambiente antes de iniciar o processo. Todas as portas precisam ser distintas. Endereços de rede exigem configuração explícita e um ambiente com acesso controlado. O protocolo TCP desta versão não autentica as pontas nem cifra os dados.

| Variável | Padrão | Valores aceitos |
| --- | --- | --- |
| `SOURCE_BIND`, `DISPLAY_BIND` | `127.0.0.1` | Endereços IPv4 locais de escuta |
| `PFD_IN_PORT`, `MFD_IN_PORT` | `12355`, `12356` | 1 a 65535 |
| `PFD_OUT_PORT`, `MFD_OUT_PORT` | `12345`, `12346` | 1 a 65535 |
| `PFD_HZ`, `MFD_HZ` | 120, 50 | 1 a 500 |
| `MAX_AGE_MS` | 5000 | 1 a 5000, provisório para ensaio |
| `SOURCE_IDLE_MS` | 10000 | 100 a 600000, prazo sem nova aquisição aceita |
| `WRITE_TIMEOUT_MS` | 500 | 10 a 10000 por linha pendente |
| `MAX_CLIENTS` | 16 | 1 a 128 displays por canal |
| `TABLETS_HOST` | `127.0.0.1` | Destino do monitor Python ao usar o nome do canal |

## Diagnóstico e recuperação

- Se o processo terminar na partida, conferir o nome da variável indicada, colisões de porta e a interface de escuta. Uma falha de inicialização encerra o processo inteiro.
- Se o monitor desconectar, conferir a origem, o LF, os campos obrigatórios e os relógios. Os contadores de perda e rejeição saem em `stderr`. O serviço não grava arquivos de telemetria. A retenção e a rotação dos diagnósticos ficam com o supervisor da instalação.
- Para encerrar, use SIGINT ou SIGTERM. O reinício começa sem amostras armazenadas. A origem precisa impedir replays entre reinícios.
- Antes da migração, identificar o binário, as configurações e as versões compatíveis do produtor e do display. Preservar esses artefatos. Se o ensaio falhar, interromper a versão de teste e restabelecer o conjunto anterior em ambiente isolado. A [referência de código anterior](https://github.com/AeroRiver/servers/tree/4239055462b210bf422d235471b115a51a40f013) usava porta compartilhada e podia repetir dados vencidos. Confirmar separadamente qual versão estava instalada.
