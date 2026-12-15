# Validação do servidor

## Resultados por revisão

| Revisão | Ambiente e resultado |
| --- | --- |
| [`2f2cf278`](https://github.com/AeroRiver/servers/actions/runs/49668425052) | Código original com seis testes novos. Quatro falhas de asserção e dois tempos esgotados. Houve sobrescrita do marcador e de campos de motores, aceitação de data futura, repetição após perda da origem e falha com ordem invertida ou JSON fragmentado. |
| [`b4fdc791`](https://github.com/AeroRiver/servers/actions/runs/49669145074) | Compilação e cinco suítes C++ passaram. A descoberta Python falhou por ainda não encontrar testes de unidade do monitor. |
| [`e7f51cfa`](https://github.com/AeroRiver/servers/actions/runs/49669348210) | Cinco suítes C++, três testes do monitor e 16 de integração passaram em cada compilador. Os seis cenários originais foram repetidos usando entradas separadas. |
| [`7c6efba6`](https://github.com/AeroRiver/servers/actions/runs/49669660763) | Adicionada a verificação do prazo da linha em escrita e uma medição de cadência. Passaram cinco suítes C++, três testes do monitor e 17 de integração por compilador. |
| [`8d9b6020`](https://github.com/AeroRiver/servers/actions/runs/49671930841) | O [runner Linux ARM64](https://github.com/AeroRiver/servers/actions/runs/49671930841/job/152998070352) confirmou `aarch64` e passou nas cinco suítes C++, nos três testes do monitor e nos 17 de integração. A revisão ampliou a matriz de CI sem modificar o código C++ ou Python. |

O workflow usa runners Ubuntu 24.04 hospedados pelo GitHub. A matriz inclui GCC em x86-64 e ARM64 e Clang com AddressSanitizer e UndefinedBehaviorSanitizer em x86-64. O ensaio ARM64 não comprova a configuração de uma placa específica. [Logs do GCC](https://github.com/AeroRiver/servers/actions/runs/49669660763/job/152990075261) · [Logs do Clang](https://github.com/AeroRiver/servers/actions/runs/49669660763/job/152990075604).

## Reproduzir

Na raiz, use `make test` em Linux com as dependências do [README](../README.md). Para testar duas configurações de compilador, use diretórios de build independentes ou checkouts limpos. O Makefile usa o nome dos alvos para detectar recompilação. O [workflow](../.github/workflows/ci.yml) usa um runner limpo por compilador.

- [Unidade C++](../tests/unit/test_contract.cpp) verifica campos, tipos, limites, compatibilidade de nomes, fragmentação, datas, relógio regressivo e escritas parciais. Os testes de escrita avançam o deslocamento de forma determinística.
- [Monitor](../tests/unit/test_monitor.py) verifica argumentos, diferença de relógios, repetição, entrada inválida e limite da linha.
- [Regressões](../tests/integration/test_regression.py) e [integração](../tests/integration/test_streams.py) iniciam o binário real e usam sockets locais. Incluem múltiplos clientes do mesmo IP, dois canais, perda e retomada, origem duplicada, saturação, consumidor lento e erros de configuração.

## Cadência sintética

O [ensaio](../tests/integration/test_measurement.py) forneceu um quadro novo aproximadamente a cada 100 ms por canal durante 1,2 s. Cada canal tinha um leitor local. Os números pertencem à execução de `7c6efba6`.

| Compilador | Canal | Aquisições distintas | Linhas recebidas | Repetições | Idade p95 |
| --- | --- | ---: | ---: | ---: | ---: |
| GCC | PFD | 12 | 145 | 133 | 100 ms |
| GCC | MFD | 12 | 61 | 49 | 100 ms |
| Clang | PFD | 12 | 145 | 133 | 100 ms |
| Clang | MFD | 12 | 60 | 48 | 101 ms |

A idade inclui o intervalo entre aquisições e as retransmissões. Não equivale à latência da rede. O resultado descreve um ensaio curto no mesmo host. Manter as frequências atuais até medir carga, perda, idade e consumo dos leitores no ambiente de referência.

## Consumidores Android

Cada ensaio adicional compilou a revisão `7c6efba6` do servidor em um runner Linux. Um emulador Android 35 iniciou o aplicativo de simulação e um emissor sintético. O redirecionamento TCP levou os dados ao processo C++ e trouxe a saída ao cliente do aplicativo. Os dois testes instrumentados passaram. Os registros dos consumidores permanecem nos respectivos ambientes de desenvolvimento.

| Ensaio | Resultado |
| --- | --- |
| PFD | A aquisição original, o identificador, o papel do marcador e a altura lateral foram preservados. O teste conferiu a velocidade no painel e o estado indisponível após o encerramento da origem. |
| MFD | O teste conferiu dois motores, a data original, pressão de 3 bar, temperatura negativa, código de alerta desconhecido e a sugestão. Ao perder a origem, o painel ficou oculto e os cartões de motor foram retirados da tela. |

Os testes usaram o perfil de simulação, um canal por emulador. As portas de produção, os relógios de equipamentos distintos e a cadeia física não foram avaliados nesses ensaios. O teste simultâneo dos canais usa leitores locais no Linux.

## Antes da integração

1. Registrar SHA, binários, configurações, função de cada conexão e versão do produtor. Em cada ponta, registrar o desvio para uma referência de tempo comum e sua incerteza antes e depois do ensaio.
2. Usar um conjunto sintético conhecido e comparar o horário e as medições na origem, na saída TCP e no consumidor. Calcular a diferença entre recepção e aquisição somente quando os relógios forem comparáveis. Registrar separadamente o atraso local e a idade total.
3. Verificar campos ausentes, data futura, repetição, atraso, falha de um grupo, silêncio, desconexão e retomada. Inverter a ordem de conexão, reiniciar o servidor e assegurar que o produtor não reapresente amostras anteriores como novas.
4. Repetir com a quantidade de displays prevista, sob carga sustentada. Medir uso de CPU, memória e filas. Registrar limites acordados, resultados observados, responsável e evidências.
5. Validar o retorno ao conjunto de versões anterior em ambiente isolado. Não publicar logs reais, endereços internos ou dados identificáveis neste repositório.
