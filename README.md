# MX Água — moedeiro + Pix (ESP32)

Código da máquina de água com moedeiro e Pix (Mercado Pago), para ESP32-S3.

Antes de compilar, troque os valores marcados com SEU_, SUA_, IP_DO_DVR, usuario_do_dvr e senha_do_dvr.

## Versão atual: V20 (26/12/2026)

- Confere o caixa do Mercado Pago a cada poucos segundos e repõe o QR quando ele fica vazio.
- Funciona também para pedidos abertos antes de a máquina religar.
- Manda o quadro do QR e a situação do moedeiro para a página do app e aceita o pedido de reinício feito por ela.
- A aba Sistema mostra se o QR está valendo, as últimas reposições, os últimos problemas e a explicação da falha.

## V19

- Põe um pedido Pix novo no caixa assim que um pedido antigo termina.
- Troca o pedido a cada 10 minutos. Cada pedido vale 15 minutos.
- Mostra na página o que está no caixa do Mercado Pago (só leitura).

## V18

- Troca o pedido Pix a cada 5 minutos, mesmo quando o Mercado Pago recusa o cancelamento.
- Continua conferindo os pedidos anteriores para não perder pagamento.
- Mostra na página o motivo completo da última recusa.

## V17

- Um pedido Pix de cada vez: encerra o anterior antes de abrir outro, inclusive ao ligar.
- Troca o pedido a cada 35 minutos (10 na primeira hora). Cada pedido vale 1 hora.

## V16 (25/12/2026)

- A máquina envia o diagnóstico e os últimos problemas para a página do app. Não precisa criar pinos novos no Blynk.
- Significado de cada item e código de erro: [DIAGNOSTICO.md](DIAGNOSTICO.md).

## V14 (25/12/2026)

- O QR do Pix se recupera sozinho: a máquina abre um pedido novo a cada 10 minutos, sem depender do cancelamento do anterior.
- Os pedidos anteriores continuam sendo conferidos; se um deles for pago, a água é liberada.
- Cada pedido vale 30 minutos (antes, 24 horas).
- A página da máquina mostra "Pix agora" e "Último problema do Pix".
- Sensor de presença no GPIO 18 (ESP32-S3).
