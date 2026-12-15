# Pendências de integração da telemetria

A branch `docs/compatibilidade-pfd` contém as correções dos dois canais. O [código testado](https://github.com/AeroRiver/servers/commit/7c6efba6dba2adb6afaa1fb90429f0ccb4af05ce) passou na [CI com GCC e Clang](https://github.com/AeroRiver/servers/actions/runs/49669660763). A instalação exige revisar o papel de cada conexão, as datas de aquisição e as unidades na origem.

[Compilação e recuperação](README.md) · [Contrato](docs/telemetry-contract.md) · [Arquitetura](docs/architecture.md) · [Resultados e roteiro](docs/validation.md)

## 1. Confirmar a origem e os dados

- [x] Mapear o [servidor anterior](https://github.com/AeroRiver/servers/blob/4239055462b210bf422d235471b115a51a40f013/server.cpp). A ordem de conexão determinava quem produzia os dados. A identificação textual do produtor não comprova o modelo ou a versão usados.
- [x] Especificar o formato UTF-8 por linha, dimensões, tipos, unidades conhecidas, campos opcionais e tratamento de falhas. Fornecer exemplos de [PFD](tests/fixtures/pfd.json) e [MFD](tests/fixtures/mfd.json).
- [x] Exigir `sample_time_ms` em milissegundos Unix UTC. Preservar o horário nas repetições e os instantes independentes do MFD. A origem responde pelo instante real da aquisição.
- [ ] Identificar em cada instalação o programa, a revisão, o bloco que serializa os sinais e a função de cada conexão. Confirmar unidades, tipos de motor, convenções de erro e posições de preenchimento. Acordar a representação de vários marcadores, se necessária.
- [ ] Medir o desvio dos relógios e o atraso do caminho real. Validar o limite provisório de cinco segundos e os critérios de expiração de cada grupo.

## 2. Reproduzir os defeitos e manter as regressões

- [x] [Reproduzir seis falhas](https://github.com/AeroRiver/servers/actions/runs/49668425052) antes das correções. A mesma suíte verifica identificadores de marcador, medições e sugestão do MFD, data futura, perda da origem, ordem de conexão e fragmentação.
- [x] Automatizar compilação e testes no [GitHub Actions](.github/workflows/ci.yml). Os [resultados por SHA](docs/validation.md) incluem a execução intermediária em que faltavam testes do monitor e as execuções após a correção.
- [x] Validar casos de campos ausentes, zeros, nulos, vetores, relógio, repetição, retomada e recuperação de linhas inválidas. Conferir os dois canais simultâneos e um consumidor lento.

## 3. Corrigir as quatro prioridades

- [x] **Contrato e horário.** [Validar](src/contract.cpp) antes de atualizar o estado. Preservar `id`, `isWaypoint`, `suggestion`, campos de motores, unidades e datas. Não inserir valores fixos.
- [x] **Validade e perda da origem.** A [janela](include/telemetry/session.hpp) considera idade na chegada e prazo monotônico. Encerrar a saída no vencimento, mensagem inválida ou perda do produtor. Exigir aquisição nova na recuperação da sessão.
- [x] **Identificação.** Separar as entradas configuráveis 12355 e 12356 das saídas 12345 e 12346. Permitir a conexão do consumidor antes da origem e múltiplos leitores no mesmo IP.
- [x] **TCP.** Reconstituir linhas fragmentadas e consecutivas. Limitar memória, tratar escritas parciais e verificar o prazo da linha pendente. Desconectar leitores lentos sem bloquear os outros.

## 4. Manutenção

- [x] Validar a [configuração](src/config.cpp) na partida, definir limites de escrita e inatividade, controlar o ciclo de vida dos sockets e registrar transições e contadores. Nenhum arquivo local de telemetria é gerado.
- [x] Distinguir aquisição, recepção, repetição e diferença de relógios no [monitor](tablets.py). O cálculo da idade requer a opção `--synced`.
- [x] Separar entrada, configuração, contrato, controle da validade e transporte. Preservar o Makefile, os comandos de compilação e a interface do monitor. Documentar execução, diagnóstico e recuperação.
- [x] [Medir a cadência sintética](docs/validation.md#cadência-sintética) e manter 120 Hz e 50 Hz como configuração inicial.
- [ ] Medir carga sustentada, filas, repetições e idade com os consumidores previstos. Definir retenção e rotação dos diagnósticos no supervisor da instalação.
- [x] Executar a [matriz Linux](https://github.com/AeroRiver/servers/actions/runs/49671930841) e conferir `aarch64` no runner ARM64. A arquitetura do processador foi verificada em CI. O equipamento físico permanece pendente.

## 5. Integração

- [x] Testar o binário por TCP com produtores e leitores sintéticos em loopback. A execução final passou nas cinco suítes C++, nos três testes Python do monitor e nos 17 testes de integração em cada configuração da matriz.
- [x] Conferir a indicação e a perda da origem nos consumidores de teste. Dois ensaios em emuladores Android 35 usaram o binário compilado da revisão `7c6efba6`. PFD e MFD apresentaram os dados sintéticos e ocultaram as medições após o encerramento da conexão de entrada. O [registro de validação](docs/validation.md#consumidores-android) descreve os limites.
- [ ] Repetir o roteiro em bancada isolada com as versões de referência. Conferir portas, rede, relógios, recuperação e retorno à versão anterior. Registrar SHA, ambiente, entrada, esperado, observado, evidência e responsável.
- [ ] Revisar o contrato e os resultados com os responsáveis pelos produtores e pelos displays antes da integração.

Este repositório é público. Mantenha capturas reais, endereços internos, identificadores de equipamentos, credenciais e referências privadas fora dele.
