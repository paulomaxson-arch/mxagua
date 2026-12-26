# Diagnóstico da máquina MX Água

Como ler o quadro **Diagnóstico da máquina** na página do app (a partir da V16) e o quadro **Sistema** na página da própria máquina.

A máquina envia os dados sozinha, a cada 5 minutos ou quando algo importante muda. Os dados só aparecem depois de entrar com a senha do painel. Nenhum registro é gravado neste repositório, que é público.

## O que significa cada item

| Item | O que quer dizer |
|---|---|
| Pix | "Funcionando" ou "FALHANDO há X min". Só acusa falha depois de 30 segundos. |
| Pedido do Pix | Situação do pedido aberto no Mercado Pago (tabela abaixo). |
| Pedido aberto há | Idade do pedido. O normal é até 24 horas: a máquina só troca sozinha às 4h, no reinício. |
| Última criação de pedido | "OK" ou o código do erro (tabela abaixo). |
| Ligada há | Tempo desde o último reinício. |
| Motivo do último reinício | Por que a placa reiniciou. "Reinicio preventivo diario" (4 h da manhã) é normal. |
| Sinal do Wi-Fi | De -30 a -67 é bom, de -68 a -80 é médio, abaixo de -80 é fraco. |
| Memória livre | O mínimo é o menor valor desde que ligou. |
| Sensor de presença | Se havia movimento no momento do envio. |
| Vendas esperando envio | Vendas que ainda não foram para a planilha. O normal é 0. |

## Situação do pedido do Pix

| No app | No Mercado Pago | Significado |
|---|---|---|
| aberto, esperando pagamento | `created` | Normal: o QR está pronto para receber. |
| pago | `processed` | O cliente pagou. |
| vencido | `expired` | Passou da validade. A máquina abre outro. |
| cancelado | `canceled` | Foi cancelado. A máquina abre outro. |

## Códigos de erro

| Código | Significado | O que fazer |
|---|---|---|
| Negativo (ex.: -1, -11) | A máquina não conseguiu conversar com o Mercado Pago. | Conferir a internet e o Wi-Fi. |
| 400 | O Mercado Pago não aceitou os dados do pedido. | Conferir o valor do Pix e o código do caixa. |
| 401 ou 403 | Acesso recusado. | Conferir o Access Token. |
| 404 | Pedido ou caixa não encontrado. | Conferir o código do caixa (POS). |
| 409 | Conflito: o pedido não podia ser alterado naquele momento. | Normalmente se resolve no pedido seguinte. |
| 429 | Consultas demais em pouco tempo. | Esperar alguns minutos. |
| 500 ou maior | Problema do lado do Mercado Pago. | Esperar. A máquina tenta de novo sozinha. |

## Mensagens em "Últimos problemas"

| Mensagem | Significado |
|---|---|
| nao abriu pedido novo | Três tentativas seguidas de abrir pedido falharam. A máquina continua tentando. |
| consulta falhando, pedido trocado | A máquina ficou 1 minuto sem conseguir consultar o pedido e abriu outro. |
| pedido nao cancelava, pedido trocado | O Mercado Pago recusou o cancelamento e a máquina abriu outro pedido. |
| preso ... | O pedido continua aberto, mas o Mercado Pago não deixou cancelar. A máquina abre outro e continua conferindo este. O motivo completo aparece em "Última recusa de cancelamento", na página da máquina. |
| Pix pago durante o reinicio | Um pagamento entrou enquanto a máquina reiniciava. A água não foi liberada: confira com o cliente. |
| preso in_store_order_delete_error | O pedido não estava mais no caixa. É esperado aparecer logo depois que um pedido antigo termina; a máquina abre outro na hora. |
| caixa vazio, QR reposto | A máquina viu o caixa vazio e pôs um pedido novo. O QR volta sozinho em segundos. |
| ligou: ... | A máquina foi ligada ou reiniciou, com o motivo. |

A placa guarda os 6 últimos, mesmo sem energia. O app mostra os que couberem no envio, do mais novo para o mais velho.

## QR Code inválido: o que fazer

1. Abra o diagnóstico e tire um print **antes** de desligar a máquina.
2. Desligue e ligue a máquina.

**Histórico:** em 25/12/2026 o QR ficou inválido com o pedido `created` e a consulta respondendo HTTP 200. Religar a máquina abriu um pedido novo e o QR voltou. A V16 trocava o pedido a cada 10 minutos, mas o QR voltou a ficar inválido com um pedido recém-aberto. Na V17, o pedido que dava QR inválido em dois bancos era o mesmo que o Mercado Pago recusava cancelar (erro 400), embora continuasse `created`. O motivo da recusa era `in_store_order_delete_error`, sem pagamento em andamento. Causa, repetida em caixas de teste do Mercado Pago em 26/12/2026: quando um pedido antigo vence ou é cancelado, o Mercado Pago esvazia o caixa mesmo que já exista um pedido novo nele. O novo continua `created`, mas o QR dá inválido e o cancelamento volta com esse erro. A V20 confere o caixa a cada 10 segundos e, se ele estiver vazio, abre outro pedido na hora.

**Segundo Pix recusado:** na tarde de 26/12/2026, o segundo Pix seguido da mesma pessoa foi recusado, em dois bancos, com pedidos de 30 horas e também de 15 minutos. A causa ainda não está confirmada. O botão "Ver motivo das recusas do Pix", na página da máquina, lê no Mercado Pago a situação dos pagamentos das últimas 6 horas. Ele só lê e não mostra dados de quem pagou.

## Configuração no Blynk

Não precisa criar nada: o diagnóstico vai junto com o status da máquina, no pino V5, que já existe. Por isso o texto do status no aplicativo do Blynk fica mais comprido.

## Quadro "QR do Pix" na página do app

Mostra se o QR está valendo, a hora em que a máquina informou isso, quantas vezes ela repôs o QR e as 3 últimas reposições. Precisa da V20 completa.

## Reiniciar a máquina pela página do app

O botão fica no quadro Diagnóstico e pede dois toques. O pedido vai pelo pino V5, que já existe, e vale por 2 minutos. A máquina não reinicia no meio de uma venda. Se ela estiver offline ou travada, o pedido não chega.

## Água consumida

Cada venda guarda por quantos segundos a água foi liberada. O tempo do garrafão cheio (45 s) equivale a 20 litros. É uma conta aproximada, não uma medição.

## Página ao vivo

Com a página aberta e em uso, ela consulta a máquina a cada 1 segundo, e a máquina avisa sensor, botão e campainha na hora (precisa da "V20 ao vivo").

Cada consulta gasta uma mensagem do plano do Blynk, que no grátis é de 100 mil por mês. Por isso a página volta a consultar a cada 10 segundos depois de 5 minutos sem toque, ou depois de 2.000 consultas no dia em cada aparelho. Escondida, ela não consulta.

## Avisos no celular

Chegam pelo Blynk, no evento "Reiniciou", que já existe. Não precisa criar nada. A máquina avisa quando:

- o QR do Pix fica parado por 5 minutos (repete a cada 3 horas) e quando ele volta;
- passa muitas horas sem vender. O padrão é 6 horas, muda na página do app, e 0 desliga. Só conta das 7h às 20h, no máximo 1 aviso por dia.

Sem internet a máquina não consegue avisar. Nesse caso vale o aviso "Offline" do próprio Blynk.

## Histórico

A máquina guarda os 8 últimos reinícios, com data e motivo, e os 11 últimos eventos (QR parado, QR voltou, falta de venda, internet e Wi-Fi). Eles continuam guardados se faltar energia. A página busca quando você abre o quadro "Avisos e histórico".

## Planilha

No relatório, escolha o período e toque em "Baixar planilha deste período". O arquivo é montado no próprio aparelho.

**Reposição em bola de neve (corrigido em 26/12/2026):** com pedidos de 15 minutos, cada pedido vencido esvaziava o QR, a máquina repunha e o pedido anterior ficava para vencer depois, esvaziando de novo. Foram 197 reposições em cerca de 4 horas. Agora o pedido vale 125 dias, um pedido antigo que termina não derruba o atual e o caixa é conferido a cada poucos segundos.
