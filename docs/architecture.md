# Fluxo e limites do serviço

```mermaid
flowchart LR
    P[Produtor PFD] -->|TCP 12355| A[Validação PFD]
    M[Produtor MFD] -->|TCP 12356| B[Validação MFD]
    A --> C[Última aquisição PFD]
    B --> D[Última aquisição MFD]
    C -->|TCP 12345| E[Displays PFD]
    D -->|TCP 12346| F[Displays MFD]
```

[server.cpp](../server.cpp) registra o encerramento e chama a [configuração](../src/config.cpp). A entrada de cada canal aceita um produtor. Uma segunda origem é recusada enquanto a primeira ocupa a porta. Vários displays podem compartilhar o mesmo IP. Um display pode conectar antes da origem e aguardar a primeira aquisição. A sua conexão é somente de leitura.

## Responsabilidades

1. O [servidor TCP](../src/server.cpp) usa sockets não bloqueantes e um único laço `poll`. Cada passagem lê no máximo 8192 bytes por origem e limita o número de novas conexões. Os descritores têm um único dono.
2. [Lines](../include/telemetry/session.hpp) conserva o fragmento incompleto da sessão. O [parser](../src/contract.cpp) valida cada linha de acordo com o canal. Todos os objetos completos recebidos no mesmo bloco passam pela validação.
3. [Window](../include/telemetry/session.hpp) conserva uma aquisição válida por canal e o maior instante aceito durante a execução. Uma aquisição nova pode ter os mesmos valores. Repetir uma data com conteúdo diferente invalida o estado.
4. A distribuição usa a amostra mais recente disponível na próxima atualização. Se o produtor for mais rápido, uma amostra intermediária pode não chegar à tela. O serviço não é um gravador de todos os eventos. Uma origem que exige entrega garantida de cada mudança precisa de outra política.
5. Cada display mantém uma linha em escrita e no máximo uma próxima. Uma escrita parcial conserva seu deslocamento. Uma nova linha só substitui a próxima da fila. A cada envio o serviço verifica o prazo da linha, inclusive quando outra aquisição já está válida. Um display lento pode perder a conexão sem bloquear os demais.

## Falhas observáveis

Uma linha inválida, perda da origem, leitura vencida ou regressão do horário esvazia o estado do canal e fecha seus displays. O consumidor percebe o fim do fluxo ou erro de conexão, oculta os dados e pode tentar reconectar. Uma linha inválida não obriga a reiniciar o produtor. O servidor aguarda outra aquisição com horário mais recente. Após inatividade da origem, ele também libera a porta de entrada para outra sessão.

A validade considera a idade em UTC e o relógio monotônico local. O menor prazo observado prevalece. O servidor não consegue retirar bytes já entregues ao sistema operacional. Cada consumidor precisa validar a idade novamente na recepção e ao atualizar a tela. A comparação de instantes não sobrevive a um reinício do processo.

## Observabilidade

O processo registra transições e, a cada minuto e no encerramento, os totais por canal. `accepted` conta aquisições novas, `repeated` conta repetições na entrada e `sent` conta linhas completas enviadas aos displays. `invalid` e `expired` indicam rejeição e vencimento. `replaced` conta próximas linhas substituídas, `dropped` conta falhas ou atrasos de escrita e `refused` contabiliza conexões recusadas. Uma linha enviada não comprova que o display a exibiu.

O Makefile mantém a interface de compilação existente. Com um executável e uma suíte C++ de unidade, a migração para outro sistema de build não é necessária nesta revisão.
