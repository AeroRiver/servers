# Contrato das entradas de telemetria

Este documento define o comportamento da versão em testes. Use os exemplos sintéticos de [PFD](../tests/fixtures/pfd.json) e [MFD](../tests/fixtures/mfd.json) como modelos e acrescente `sample_time_ms` no momento da aquisição de teste. Consulte o [exemplo executável](../README.md#ensaio-local-com-dados-sintéticos).

## Transporte e tempo

Cada linha TCP contém um único objeto JSON em UTF-8, terminado por LF. CRLF é aceito. O limite é de 16.384 bytes antes do LF, incluindo eventual CR. O serviço rejeita prefixo BOM, NUL, chaves repetidas e profundidade acima do limite de oito níveis. Uma linha pode atravessar vários blocos TCP. Uma leitura pode conter várias linhas. Uma linha excessiva é descartada até o próximo LF. Um fragmento sem delimitador é descartado ao fim da sessão. Um produtor que usa preenchimento fixo com zeros ou objetos consecutivos sem LF precisa ajustar o enquadramento.

Ambos os canais exigem `sample_time_ms` inteiro positivo, em milissegundos desde a época Unix em UTC. A data pertence à aquisição feita na origem. A mesma aquisição conserva a data em todas as retransmissões. O tempo da simulação, uma string com a hora do dia, a chegada ao servidor e a publicação no TCP não substituem essa data.

| Condição na entrada | Efeito |
| --- | --- |
| Nova aquisição válida e idade menor que `MAX_AGE_MS` | Atualiza o quadro, mesmo quando os valores são iguais aos anteriores. |
| Mesmo instante e mesmo objeto válido | Mantém o prazo original e a primeira representação recebida. |
| Data anterior, futura, vencida ou mesmo instante com valores diferentes | Invalida o canal e fecha as conexões de saída. |
| JSON inválido, campo obrigatório ausente ou incompatível | Invalida o canal. A origem pode se recuperar com uma aquisição nova. |
| Origem desconectada ou sem atualização dentro de `SOURCE_IDLE_MS` | Descarta o quadro e encerra as sessões do canal. Aceita um novo produtor. |
| Quadro vencido e origem ainda conectada | Fecha os displays e deixa de distribuir. Novos consumidores aguardam uma aquisição nova. |

O limite inicial é de cinco segundos para ensaio. O processo acompanha a idade em UTC e o tempo monotônico restante. O prazo só pode diminuir para a mesma aquisição. A validade de cada grupo no MFD fica a cargo do display. O servidor preserva os instantes de grupo, inclusive quando um grupo já está vencido. Consulte a [política de distribuição](architecture.md).

## PFD

Medições são números finitos representáveis em precisão simples. Strings numéricas e booleanos não representam medições. O código de erro é inteiro de 32 bits. Zero é válido. O servidor não converte unidades.

| Campos | Presença e significado |
| --- | --- |
| `Pitch`, `Roll`, `Heading`, `Attack_angle`, `Airspeed` | Obrigatórios. Confirmar unidade, referência e convenções de sinal das grandezas angulares e da velocidade do ar na origem. |
| `Height`, `Height_left`, `Height_right` | Alturas obrigatórias em metros. `HeightLeft` e `HeightRight` são aceitos quando o nome canônico correspondente está ausente. Um campo canônico presente e inválido é rejeitado. |
| `Error_code` | Obrigatório. Encaminhado sem reinterpretar a severidade. |
| `Speed`, `wp1_distance`, `wp2_distance` | Opcionais. A interface utiliza km/h e metros. Omissão e nulo permanecem indisponíveis. `Speed` e `Airspeed` são independentes. |
| `lat`, `lng`, `id`, `isWaypoint` | Se uma coordenada aparecer, exigir ambas em graus, latitude entre −90 e 90 e longitude entre −180 e 180, identificador textual não vazio e indicador booleano. |

Sem coordenadas, o servidor não cria um marcador. Quando há posição, preserva o identificador e o papel do marcador. Há um único quadro corrente por canal. Vários marcadores com a mesma data e conteúdo diferente não são suportados. Acordar um formato específico antes de enviar múltiplos marcadores por aquisição.

## MFD

`N` é o número de motores ativos. Vetores por motor têm `N` ou quatro posições. No segundo caso o consumidor usa as primeiras `N`. O comprimento e as posições ativas são verificados antes de publicar. Um sinal opcional pode faltar ou ser nulo. Vetores opcionais podem ter posições ativas nulas. Os indicadores binários aceitam booleanos ou os números 0 e 1.

| Campos | Presença e significado |
| --- | --- |
| `motor_count`, `motor_types`, `motors_rpm` | Obrigatórios. Contagem inteira de 1 a 4, tipos binários e RPM inteiras não negativas de 32 bits. Tipo 0 indica combustão e 1 indica elétrico no contrato de teste. |
| `motor_status`, `motors_error`, `rpm_errors` | Vetores opcionais independentes de estado binário, códigos inteiros e indicadores binários de falha de RPM. |
| `oil_press`, `oil_press_unit` | O vetor de pressão exige unidade `bar` ou `psi`, sem distinção de caixa. O relay preserva os valores e a unidade. |
| `oil_temp`, `motor_temp`, `voltages` | Vetores opcionais, óleo e motor em °C e tensão em V. |
| `bat_volt`, `net1_volt`, `net2_volt` | Tensões em V. |
| `bat_temp`, `internal_temp`, `external_temp` | Temperaturas em °C. Leituras independentes, inclusive valores negativos e zero. |
| `fuel_used`, `fuel_rem`, `helice_step` | Valores numéricos. A interface de teste indica combustível em litros. Confirmar o passo e as unidades na instalação. |
| `doors` | Exatamente quatro indicadores binários, 1 para aberta. |
| `alerts` | Até 128 códigos inteiros de 32 bits. Uma lista vazia difere de um campo ausente ou nulo. O servidor não filtra códigos desconhecidos. |
| `suggestion` | Texto opcional encaminhado sem substituição. A interpretação fica com o consumidor. |
| `connection_status` | Quando presente, precisa ser `connected`, sem distinção de caixa. |
| `group_time_ms` | Opcional para aquisição conjunta. Se presente, exige `motors`, `electrical`, `fuel`, `doors` e `alerts`, cada um inteiro positivo em UTC e no máximo igual a `sample_time_ms`. |

Campos adicionais são preservados quando o objeto atende ao contrato do canal. O servidor não completa leituras ausentes, não atribui datas e não registra os dados recebidos. Tipos físicos, escalas, significado dos códigos e tolerâncias continuam sujeitos a validação na fonte.
