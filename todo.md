# Pendências de integração da telemetria

O primeiro passo é identificar quem produz a mensagem do PFD e confirmar o contrato com uma amostra sintética. Este roteiro registra a revisão estática do [servidor em `4239055`](https://github.com/AeroRiver/servers/tree/4239055462b210bf422d235471b115a51a40f013). A [primeira execução](https://github.com/AeroRiver/servers/actions/runs/49668425052) reproduziu seis falhas no binário anterior às correções. As entradas são sintéticas. A [rodada com dois compiladores](https://github.com/AeroRiver/servers/actions/runs/49669348210) passou nas cinco suítes C++, nos três testes do monitor e nos 16 testes de integração por compilador. A próxima rodada mede a cadência sintética e verifica o vencimento durante uma escrita parcial.

## 1. Rastrear a origem e definir o contrato

- [x] Mapear o caminho do JSON neste repositório. O [receptor](server.cpp#L296-L330) lê o TCP, a [transformação do PFD](server.cpp#L498-L502) atribui os dados do marcador e o [distribuidor](server.cpp#L375-L419) envia uma linha por objeto. O [monitor](tablets.py#L111-L139) apenas recebe e imprime os dados.
- [x] Verificar o que identifica o produtor. O [servidor](server.cpp#L459-L484) chama a primeira conexão de Simulink pela ordem de chegada. Isso não identifica o modelo, sua versão nem o bloco que monta o JSON. O modelo emissor não acompanha esta revisão.
- [ ] Registrar a versão do produtor, o bloco ou função que serializa os sinais, a interface de saída e a referência de tempo. Obter exemplos sintéticos antes e depois da transformação do servidor.
- [ ] Documentar em `docs/telemetry-contract.md` a codificação, os delimitadores, os nomes, tipos, unidades, campos obrigatórios, variantes de nomes, tratamento de nulos e convenções de erro. Separar PFD e MFD. Uma medição ausente não deve virar zero.
- [ ] Definir um campo de horário de aquisição em milissegundos Unix UTC. A origem deve preencher o inteiro positivo na aquisição. Cada retransmissão deve preservar o mesmo valor. Distinguir o relógio da simulação, o instante de aquisição e os horários de recepção e envio.
- [ ] Definir como medir a diferença entre relógios e o atraso de transporte. Avaliar 5 s como hipótese de validade em teste. Registrar o limite aprovado e o que o consumidor apresenta em cada falha.

## 2. Reproduzir as falhas antes de corrigir

- [x] Criar casos iniciais em `tests/integration/test_regression.py` para os dois canais, ordem de conexão, fragmentação, horário futuro e perda da origem.
- [x] Criar testes de unidade em `tests/unit/`, casos de integração em `tests/integration/` e mensagens sintéticas em `tests/fixtures/`. Usar portas locais de teste e execução com tempo limitado.
- [x] Automatizar compilação e testes em `.github/workflows/ci.yml`. Registrar compilador, dependências e resultado por revisão. Conferir cada falha na base e a respectiva correção no mesmo cenário.

| Ensaio | Resultado esperado |
| --- | --- |
| Mensagem válida, zero explícito e campos opcionais | Preservar os valores fornecidos e representar a ausência sem inventar medições. |
| Campo obrigatório ausente, tipo incorreto, horário ausente ou futuro | Sinalizar a falha ao consumidor e impedir a apresentação da amostra como válida. |
| Mesmo horário com TCP aberto, atraso, mensagem fora de ordem | Não renovar o prazo. Computar a idade desde a aquisição e impedir a retomada com dados antigos. |
| Mesmos valores, nova aquisição | Aceitar a amostra válida com horário que avança. |
| Silêncio, fim de fluxo e reconexão da origem | Invalidar a amostra conforme a causa e aguardar dado novo. Nenhum cliente recém-conectado recebe uma amostra vencida. |
| Consumidor antes da origem, ordem inversa e conexões simultâneas | A função de cada conexão permanece correta, inclusive após reinício. |
| Objeto em vários blocos, vários objetos juntos e entrada excessiva | Reconstituir objetos completos, limitar memória e recuperar o fluxo após entrada inválida. |
| Escrita parcial, cliente lento, PFD e MFD simultâneos | Entregar linhas completas aos clientes ativos, sem misturar canais ou bloquear os demais. |

## 3. Corrigir os quatro problemas prioritários

- [x] **Contrato e horário.** Validar o JSON do PFD antes de atualizar a [amostra armazenada](server.cpp#L282-L294). Rejeitar dados inválidos de forma observável. Não atribuir ao dado antigo uma hora nova no servidor.
- [x] **Validade e perda da origem.** Invalidar o estado ao desconectar a fonte ou reiniciar o serviço. Detectar silêncio com temporizador monotônico, respeitar a idade na chegada e interromper a repetição de dados vencidos. Definir com o consumidor como comunicar a perda. Não reutilizar o último valor válido para mascarar uma falha.
- [x] **Identificação da conexão.** Separar entrada e distribuição. Avaliar portas de entrada configuráveis, por exemplo `12355` e `12356`, preservando as saídas [PFD 12345 e MFD 12346](server.cpp#L529-L551). Validar disponibilidade e plano de migração com os dois produtores e consumidores antes de mudar qualquer porta.
- [x] **Fluxo TCP.** Manter um buffer limitado por conexão entre chamadas de [recepção](server.cpp#L311-L329). Definir como tratar preenchimento, dados incompletos e várias amostras por leitura. Documentar a política de descarte se o painel precisar somente da última amostra. Tratar escritas parciais e encerramentos durante o [envio](server.cpp#L396-L416).

## 4. Melhorias de manutenção

- [x] Preservar `id` e `isWaypoint` válidos fornecidos pelo produtor. Definir o comportamento quando não existir posição ou houver vários marcadores.
- [ ] Medir aquisição, retransmissões, atraso e carga dos consumidores antes de revisar as frequências configuradas de 120 Hz e 50 Hz.
- [x] Aplicar limites de espera de escrita e inatividade conforme a função da conexão. Um consumidor que apenas lê pode permanecer silencioso. Evitar envios bloqueantes sob o mutex compartilhado.
- [ ] Externalizar configuração com valores de exemplo e validação na partida. Registrar transições de estado e contadores de perdas. Definir diretório, rotação e retenção dos logs.
- [x] Fazer o [monitor](tablets.py) distinguir horário de aquisição, recepção local, idade e repetições. Confirmar se o relógio permite calcular a idade.
- [ ] Separar a entrada do programa, o servidor TCP, o parser, a validação e a distribuição em módulos de `src/` com interfaces em `include/telemetry/`. Avaliar CMake preservando os comandos existentes do Makefile e a compatibilidade de `tablets.py` se for organizado em `tools/`.
- [ ] Completar o README com instalação, compilação, configuração, diagnóstico e recuperação. Descrever o fluxo em `docs/architecture.md` e o roteiro de testes em `docs/validation.md`.

## 5. Verificar a integração antes de incorporar as mudanças

- [ ] Testar o binário C++ entre um produtor sintético e o consumidor real de teste. Comparar a mensagem recebida, a linha retransmitida e o estado apresentado. Rodar os cenários dos dois canais para detectar regressões.
- [ ] Repetir em bancada isolada com as versões de referência. Conferir a configuração efetiva de cada destino e a retomada após interrupções. Registrar revisões, ambiente, resultados esperados e observados, evidências e responsáveis.
- [ ] Revisar os resultados com os responsáveis pelos dados e pelos displays. Documentar pendências e recuperação da versão anterior. Uma execução de CI não comprova o comportamento do equipamento instalado.

Este repositório é público. Usar apenas mensagens sintéticas nos testes publicados. Manter capturas reais, endereços internos, credenciais e referências privadas fora do repositório.
