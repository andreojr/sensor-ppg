---
title: Movimento
description: "Detector de movimento pelo acelerômetro MPU6050: a flag que tira o BPM da tela quando o PPG não vale."
sidebar:
  order: 12
---

| | |
|---|---|
| Entrada | aceleração `ax, ay, az` em g, 100 Hz (MPU6050, I2C2) |
| Saída | `ppg_movimento_t`: `valido`, `movimento`, `energia` (g) |
| Código | `Core/Src/pds/movimento/movimento.c` (C puro), `Core/Src/imu.c` (HAL), `analise/src/analise/movimento.py` (protótipo) |
| Issue | #156 |

## Por quê

O Bland-Altman do #138 mostra que o movimento é o limite do método: sentado o RMSSD erra ~3 ms, andando
~81 ms (viés). O projeto é portátil, então o sistema precisa **saber** que está se movendo e não mostrar
BPM nesses momentos.

## Regra

- Energia = desvio padrão da magnitude `|a| = sqrt(ax² + ay² + az²)` nos últimos 100 pontos (1 s). A gravidade é
  constante em `|a|`, então parado (em qualquer orientação) a energia fica em ~0,002 g; não precisa saber a
  orientação.
- Flag `movimento`: liga quando a energia passa de **0,010 g** (`MOVIMENTO_LIMIAR_G`) e só desliga depois de
  **2 s** seguidos abaixo dele (`MOVIMENTO_ESPERA`): o artefato no PPG dura mais que o movimento (o filtro
  atrasa 1 s).
- Com a flag ligada, o julgamento da qualidade sai **não usável** (índice 0): a tela vira SINAL RUIM (sem
  BPM) e os batimentos do trecho não entram no HRV. Sem IMU (`valido = false`) nada muda.
- O julgamento é de 1 em 1 s: o BPM some em até 1 s depois da flag. O veto só reescreve a saída do
  julgamento; a qualidade continua contando as janelas boas por baixo. Então, se o PPG já está limpo, o BPM
  volta no primeiro julgamento depois de a flag desligar (até ~3 s depois de parar: a janela de 1 s esvazia e
  a espera de 2 s corre). Na placa ele voltou ~6 s depois de parar porque o próprio PPG demora a se recuperar
  do artefato (a qualidade precisa ver o sinal bom), não por uma soma fixa.
- O buzzer fica mudo durante o movimento e por 5 s depois de a flag desligar (o sinal ruim é esperado); o aviso
  de dedo retirado continua. Se o BPM voltar antes disso, os primeiros batimentos saem sem bipe.
- Serial: `m,n,movimento,energia` a 1 Hz (`n` do PPG, energia em g com 3 casas).

## Hardware (`imu.c`)

MPU6050 no endereço 0x68, **I2C2** (PB10 SCL, PB3 SDA, 100 kHz), só dele: não disputa o barramento com o sensor
(I2C1) nem com o display (I2C3). INT de dado pronto no PA7 (borda de subida, pulso), compartilhando a IRQ
`EXTI9_5` com o INT do MAX30102. Configuração: filtro digital de 44 Hz, divisor 9 (100 Hz), ±2 g. A cada volta do
laço, se o INT avisou, lê 6 bytes (~0,8 ms) com prazo de 5 ms (com o barramento preso, a HAL espera o BUSY por até 25 ms: até ~30 ms por falha, no máximo 3 vezes antes de desligar o IMU; os laços longos que perdem amostras do IMU também esticam um pouco a janela de "1 s" e a espera de "2 s", que contam amostras); no máximo uma amostra por volta (o laço mais
longo, ~16 ms, perde alguma: a janela de 1 s aguenta). Inofensivo por padrão: chip ausente, 3 falhas seguidas ou
500 ms sem INT dão `valido = false`.

## Prova no PhysioNet (`analise.movimento_validacao`)

O dataset traz o acelerômetro (`a_x`, `a_y`, `a_z`; a unidade do cabeçalho diz "g", mas os valores estão em
m/s²: dividi por 9,80665). Mesmo trecho do #138 (60 s a partir de 30 s), aceleração levada de 500 a 100 Hz por
média de 5 pontos, os 66 registros.

| Atividade | Registros | Energia mediana (g) | Tempo com flag: mín | mediana | máx |
|---|---|---|---|---|---|
| Sentado | 22 | 0,001 (de 0,001 a 0,003) | 0% | 0% | 25% |
| Andando | 22 | 0,070 (de 0,031 a 0,187) | 100% | 100% | 100% |
| Correndo | 22 | 0,166 (de 0,077 a 0,491) | 100% | 100% | 100% |

A flag **separa** as atividades: nenhum registro de andar ou correr escapa e 18 dos 22 sentados nunca ligam (os
outros 4, s4, s5, s11 e s14, têm 4 a 25% do tempo, por pequenos movimentos).

O erro do PPG contra o ECG, antes e depois de manter só os trechos sem movimento (limites de ±1,96 DP):

| Atividade | Grandeza | Registros (todos / sem mov.) | Todos os trechos | Só sem movimento |
|---|---|---|---|---|
| Sentado | BPM | 22 / 22 | −1,0 a +1,2 bpm | −1,0 a +1,2 bpm |
| Sentado | RMSSD | 22 / 22 | −12,2 a +18,3 ms | −12,2 a +18,3 ms |
| Andando | BPM | 22 / 0 | −17,4 a +19,0 bpm | sem medida |
| Andando | RMSSD | 22 / 0 | −67,8 a +229,2 ms | sem medida |
| Correndo | BPM | 22 / 0 | −2,6 a +3,6 bpm | sem medida |
| Correndo | RMSSD | 22 / 0 | −38,7 a +111,8 ms | sem medida |

**Leitura honesta:** o erro de quem anda ou corre não "diminui": **some a medida**, porque nenhum registro
tem trecho sem movimento (a flag fica o tempo todo ligada). O sistema, nesses casos, mostra SINAL RUIM em vez
de um BPM errado. Sentado nada muda (os limites reproduzem os do #138).

## Limites

- O acelerômetro do PhysioNet é outro módulo, em outro ponto: a equivalência do limiar
  (0,010 g) com o MPU6050 da placa **não está provada** pelo dataset. Na placa, parado ficou em 0,002 a
  0,004 g e balançando o braço com o dedo no sensor, de 0,02 a 0,18 g.
- O limiar é binário: não distingue "movimento que estraga o PPG" de "movimento que não estraga" (a
  respiração, um tremor leve). Só mede o movimento do sensor.
- A flag sobe assim que a energia da janela de 1 s passa do limiar: rápido com movimento forte (no protótipo,
  balanço de 1,5 Hz: ~70 ms a 0,1 g, ~130 ms a 0,05 g, ~0,5 s a 0,02 g). Depois, até 1 s de espera pelo
  julgamento da qualidade.
- O `analise.cadeia --replay` refaz a cadeia no PC **sem** a flag de movimento (a serial não manda a flag
  usada em cada julgamento): numa captura com movimento ele acusa diferenças falsas em `t,` e `h,`. Só vale
  para capturas sem movimento (ou sem IMU).
- A tabela "só sem movimento" é uma aproximação: tira os batimentos dentro da flag, sem reproduzir o
  julgamento de 1 s da cadeia. Como a flag fica 0% ou 100% do tempo, isso não muda a conclusão.

## Testes

`testes/movimento/teste_movimento.c` (parado em 3 orientações, energia = A/√2 de uma senoide, espera de 2 s,
NaN), `testes/cadeia/teste_cadeia_movimento.c` (o vetor s1_sit com a flag ligada o tempo todo, no meio e sem
IMU), `analise/tests/test_movimento.py` (o protótipo e a linha `m,`).
