---
title: Picos
description: "Detecção robusta de batimentos e BPM."
sidebar:
  order: 6
---

| | |
|---|---|
| Frente | C · Celso |
| Item do plano | 3a (Piso) |
| Entrada | filtrado |
| Saída | ppg_batimento_t, bpm_picos |
| Código | `Core/*/pds/picos/` |

**O quê:** detecção robusta de batimentos e BPM.

## Estado

| Passo | Situação |
|---|---|
| 1. Python (`analise/src/analise/picos.py`) | feito, validado em 15 registros do PhysioNet |
| 2. C (`Core/*/pds/picos/picos.c`) | feito, porte linha a linha do Python |
| 3. Teste no PC (`testes/picos/`) | feito, 3 casos contra os vetores do Python |
| 4. Placa com a fonte falsa | feito, a bancada passou na placa |
| 5. Sensor real | feito: a placa detecta igual ao Python; a qualidade com o sensor depende do suporte de dedo (abaixo) |

Esta página é atualizada em todo PR que mexe no módulo.

## Método

O detector recebe o **filtrado** (0,5 a 4 Hz, média zero, a 100 Hz) **uma amostra
por vez**, sem guardar o sinal: só o estado de `picos_t`. Tudo em `float`.

1. **Envelope de pico com decaimento:** `env = max(x, env * DECAI)`, com
   constante de tempo de 1 s. É o nível dos picos recentes e acompanha a
   amplitude quando ela muda.
2. **Limiar adaptativo:** um máximo local só é candidato se passa de
   `0,3 * env`.
3. **Período refratário de 300 ms** (200 bpm), com **candidato pendente**:
   candidato mais perto que isso do batimento anterior é rejeitado. E o
   candidato novo não vira batimento na hora: fica pendente por 300 ms, e um
   candidato **maior** nesse intervalo toma o lugar dele. Só depois do refratário
   o pendente sai como batimento. Isso corta a onda dicrótica e o ruído colado
   no pico, e impede que a corcova que o FIR deixa antes do batimento (32 a
   41% do pico, uns 200 a 250 ms antes) vire batimento e bloqueie o pico
   verdadeiro.
4. **Instante por interpolação parabólica** nos 3 pontos em volta do máximo.
   `n_pico` é a amostra inteira, no mesmo `n` da cadeia que vem na entrada
   (`ppg_amostra_t.n`, contado desde a decimação, não desde o `picos_init`),
   `fracao` em [0, 1) é a parte fracionária, e `PPG_ATRASO_AMOSTRAS` do
   `ppg.h` é descontado.
5. **Rejeição de intervalo errado:** o RR só é válido (`rr_valido`) entre 300 e
   2000 ms e entre 0,7 e 1,4 vez o RR típico (média móvel dos RR). Um
   batimento perdido faz o RR dobrar e fica de fora, e o HRV ignora esse par.
6. **BPM:** `60000 / média` dos últimos 8 RR válidos. Só vale (`valido`) com ritmo
   regular: nos últimos 8 batimentos, pelo menos 6 são "bons" (RR válido e a menos
   de 15% da mediana dos RR válidos). Isso já garante 6 RR válidos na média; o mínimo
   de 4 que havia antes (`BPM_MINIMO`) ficou redundante e saiu. Ver "Regularidade
   do BPM" abaixo.

Nos primeiros 2 s o detector só aprende o nível do sinal e não detecta (o
primeiro batimento fica sem referência). O pico é visto com 1 amostra de
atraso, porque o detector precisa da amostra seguinte para saber que passou
do máximo, e o batimento sai 300 ms (30 amostras) depois do pico (o tempo do pendente).
O `n_pico` continua sendo o do pico.

**Parâmetros:** `TAU_ENV_S = 1 s`, `LIMIAR = 0,3`, `REFRAT_S = 0,3 s`. Varredura
refeita com o filtrado do FIR (#108), já com o candidato pendente: limiar de 0,15
a 0,6, refratário de 0,25 a 0,35 s e envelope de 0,5 a 3 s. O que se viu:

- **Envelope de 1 s** foi o melhor em quase todas as combinações (em todas
  contra 2 e 3 s; contra 0,5 s perdeu só com limiar de 0,35). Provavelmente
  porque um envelope mais lento guarda o nível de um pico grande (passo,
  movimento) e rejeita o pulso verdadeiro que vem depois; não medi isso.
- **Limiar menor é melhor até 0,3:** de 0,6 para 0,3 o erro médio de BPM cai de
  3,1 para 1,0 bpm e a pior sensibilidade sobe de 66 para 80%. Abaixo de 0,25
  entram picos falsos e o erro volta a subir. O ótimo fica num platô de 0,25 a
  0,35, então não é ajuste fino sobre 15 registros.
- O **refratário** (0,25 a 0,35 s) muda pouco.

### Regularidade do BPM

**O problema.** Um sinal sem pulso (dedo mal apoiado) também gera "batimentos": o detector acha picos no
ruído, com RR de ~300 a ~1 500 ms. Cada RR pode passar sozinho pela faixa do `rr_valido`, e o `valido` do BPM,
que só pedia 4 RR válidos, **acreditava em 94% dos batimentos** (100% depois dos 8 primeiros, a mesma base da tabela abaixo) num ruído sem pulso (medido com ruído branco passando
pelo mesmo filtro e pelo picos). Só o picos, que vê a forma do sinal, consegue reconhecer que os batimentos não
formam um ritmo.

**A regra.** `picos_bpm().valido` agora também exige ritmo regular: nos últimos **8 batimentos** (o `picos_t`
guarda o `rr_valido` e o `rr_ms` de cada um), pelo menos **6 são bons**, isto é, têm RR válido e esse RR está a
menos de **15%** da mediana dos RR válidos. O `ppg.h` não muda: só fica mais estrito o que `ppg_bpm_t.valido`
significa ("BPM confiável pelo picos"). O BPM em si continua sendo a média dos últimos 8 RR válidos.

**Como se escolheu.** Os números 6 de 8 e 15% eram o ponto de partida; a variante também mudou, pelos dados
(`uv run python -m analise.picos_validacao --regularidade`, nos 66 registros do PhysioNet, baixados se faltarem, e em
12 trechos de 60 s de ruído branco, fração do tempo com o `valido` ligado):

| | todos os RR válidos perto da mediana (10 / 15 / 20 / 25%) | **6 de 8 bons** (10 / **15** / 20 / 25%) |
|---|---|---|
| sentado (22) | 72 / 89 / 95 / 98% | 91 / **97** / 99 / 100% |
| andando (22) | 34 / 47 / 51 / 54% | 48 / **52** / 54 / 57% |
| correndo (22) | 61 / 75 / 79 / 82% | 75 / **80** / 82 / 84% |
| **ruído sem pulso (12)** | 0 / 2 / 5 / 10% | 1 / **3** / 8 / 14% |

- **Exigir que *todos* os RR válidos fiquem perto da mediana** (a primeira ideia) rejeita o ruído tão bem quanto,
  mas **derruba o BPM de gente saudável com HRV alta**: a `s9_sit` (RMSSD de 84 ms) fica com o `valido` ligado só 58%
  do tempo, e uma única extrassístole desliga o BPM por 8 batimentos. Por isso a regra virou "6 de 8 bons": uma ou
  duas fora do ritmo não derrubam, e o ruído continua caindo em 3%.
- **15%** é o meio-termo: a 20% o ruído passa a ser aceito em 8% do tempo (14% a 25%), e a 10% já se perde o
  BPM de gente saudável (91% sentado, 48% andando).
- **Andando e correndo, o `valido` fica bem mais desligado** (52% e 80% do tempo, piores `s11_walk` com 0% e `s8_run`
  com 4%; sentado, o pior é `s17_sit` com 78%). Nos registros andando em que ele fica baixo (s8, s10 a s14), o BPM do
  picos erra de 5 a 17 bpm contra o ECG: desligar ali é o comportamento certo, não uma perda.
- No registro com movimento forte, `s2_walk`, o `valido` fica ligado em só 22% dos batimentos, que é o certo: o
  BPM dele erra 8,4 bpm.

**Na placa** (`-DBANCADA_PICOS=ON`, Release, 22/11/2026, com a regra nova):

```text
# bancada picos: 47 batimentos (esperado 47), 0 fora da tolerancia, erro max 0 milesimos
# bancada picos: ciclos por amostra med 108 max 1286 (orcamento 9600): OK
```

A bancada confere também o `bpm_valido` de cada batimento. No `s3_sit` ele só desliga nos 8 primeiros e depois fica
ligado: na STM32 roda a espera dos 8 batimentos e o caso regular. A mediana, o 6 de 8 e o desligar/religar são
conferidos no teste em C do PC (`ritmo_misto`).

**Limitações.**

- **Com arritmia de verdade, o `valido` desliga.** Fibrilação atrial, bigeminismo ou extrassístoles frequentes não
  formam um ritmo por esse critério, e o picos deixa de dar BPM. É a escolha de "só mostrar quando tem certeza".
  O picos não distingue arritmia de sinal ruim; o módulo `qualidade` (pulso presente) é o segundo teste.
- **Latência:** o `valido` só liga com 8 batimentos no histórico (~6 a 10 s a 75 bpm), contra 4 RR válidos antes, e
  volta a ligar só depois de os batimentos bons voltarem a ser 6 dos últimos 8.
- **O BPM é média, não mediana:** com 7 ou 8 RR válidos e 1 ou 2 fora do ritmo, esses entram na média. A regra só
  decide se mostra ou não.

**Captura real (dedo mal apoiado, `--confere`).** Aquela captura tinha 49% de RR válidos e RR de 300 a 1 600 ms
(ver "O que isso valida e o que não valida"), o mesmo perfil do ruído da varredura (52 a 66% de RR válidos, média de 60%), em que
o `valido` liga 3% do tempo. A captura em si não está no repositório e **não foi reprocessada** com a regra nova.

**Vetores de teste:** `uv run python -m analise.picos` (em `analise/`) grava
`testes/picos/vetores/` com a entrada e a saída do Python. O teste em C
(`testes/picos/teste_picos.c`) roda o `picos.c` sobre a mesma entrada e compara:
instantes, `rr_valido` e `bpm_valido` exatos, `fracao`, `rr_ms` e BPM com tolerância de 0,01. O vetor sintético
`ritmo_misto` (ritmo, uma pausa de 1 000 ms, 10 pares de RR de 600 e 1 000 ms que passam um a um pelo `rr_valido`, e o
ritmo de volta) faz o `valido` ligar, desligar e voltar, e confere C e Python nessas transições.

## Validação

Contra o ECG do PhysioNet (Pulse Transit Time PPG): 5 pessoas × (sentado,
andando, correndo), 60 s de cada registro a partir de 30 s, sobre o `filtrado_ir`
da fonte falsa (o FIR do módulo `filtro`, com o atraso de `PPG_ATRASO_AMOSTRAS`
descontado pelo picos). Reproduzir: `uv run python -m analise.picos_validacao`.

O pico do PPG chega **100 a 155 ms depois** do pico R (tempo de trânsito do pulso),
então o atraso de cada registro é estimado e descontado antes de contar. Os
2,6 s do início (aquecimento) ficam fora da conta. Acerto: pico do PPG a
menos de 150 ms do R mais o atraso.

| Atividade | Registros | Sensibilidade | Precisão | Erro do BPM (mediana) |
|---|---|---|---|---|
| sentado | 5 | 97,2 a 98,5% | 95,7 a 97,3% | 0,14 bpm |
| correndo | 5 | 84,6 a 98,7% | 88,9 a 97,7% | 0,15 bpm |
| andando | 5 | 80,5 a 97,6% | 89,0 a 96,7% | 0,23 bpm |

Média dos 15: **sensibilidade 95,4%, precisão 95,2%, erro de BPM de 0,97 bpm**.
Para comparar: com o filtrado antigo (fase zero) eram 94,3%, 95,4% e 2,45 bpm; com
o FIR e o detector sem o candidato pendente, 88,4%, 89,5% e 2,10 bpm.
O "erro do BPM" aqui é o do BPM médio do trecho de 60 s (60000 / média dos RR
válidos detectados) contra o do ECG, não o `picos_bpm()` batimento a
batimento (últimos 8 RR).
O erro do intervalo RR (nos pares de acertos seguidos) tem mediana de 3 a 5 ms
sentado e de 8 a 45 ms em movimento.

**Limitação conhecida:** em `s2_walk` e `s2_run` o movimento gera artefatos
maiores que o pulso, e o detector segue os passos em vez do coração (erro de
BPM de 8 e 3,5 bpm; sensibilidade de 80 e 85%). Nenhum parâmetro resolve isso:
é o papel do módulo `qualidade` marcar esse trecho como inutilizável
(`usavel = false`); a tela não mostra o BPM nesse trecho (decisão do BPM confiável), e o
RR desses batimentos fica de fora do HRV.

**A corcova do FIR (`s3_sit`), resolvida:** o FIR de fase linear deixa uma corcova
antes do batimento. Sem tratamento, ela passava do limiar, virava batimento e o
refratário bloqueava o pico verdadeiro: sensibilidade de 50% nesse registro, e
batimentos deslocados saindo com `rr_valido = true` (RR de 679 e 894 ms contra
~790 reais). Com o candidato pendente o `s3_sit` voltou a **98,5%**. Para conferir o
que o HRV enxerga (e a validação por pares casados não mostra), nos 5 registros
"sentado": **nenhum RR marcado como válido destoa mais de 15% dos intervalos do
ECG**, e o erro do RMSSD fica entre −0,2 e 4,2 ms. Isso vale **só para sentado** (s1 a
s5); com movimento o erro do HRV é muito maior (andando, viés de +81 ms no RMSSD): ver
[Concordância com o ECG](#concordância-com-o-ecg-bland-altman), abaixo. O teste
`test_corcova_antes_do_pico_nao_toma_o_lugar` reproduz o defeito.

**O BPM não expira sozinho:** depois de 8 batimentos regulares, `picos_bpm()` continua
`valido` com o último valor mesmo que não chegue batimento novo (dedo
retirado, sinal parado). Quem põe o "--" no display nesse caso é a decisão do BPM
confiável (`qualidade_bpm_confiavel()`): o último batimento tem que ter no máximo 3 s.

### Concordância com o ECG (Bland-Altman)

**Referência:** o ECG do PhysioNet (picos R marcados à mão), nos 66 registros (22 pessoas
× sentado, andando e correndo), 60 s a partir de 30 s, o mesmo trecho da fonte falsa.
Cada registro dá um par (sensor-ppg, ECG) por grandeza:

- **BPM do picos:** `60000 / média dos RR válidos` dos 60 s, contra `60 / média dos RR`
  do ECG. Não é o `bpm_picos` que vai para a tela (média dos 8 últimos RR, só quando a
  `qualidade` libera).
- **BPM da FFT:** média das saídas válidas do [espectral](../espectral/), contra o BPM do
  ECG na janela de cada saída.
- **SDNN e RMSSD:** dos RR válidos do **detector de picos**, direto, **sem passar pelo
  módulo [hrv](../hrv/)** (janela, cobertura, `rr_usado` da qualidade), contra os RR do ECG
  (picos R a 500 Hz). No RMSSD, um RR rejeitado quebra a sequência: só entram diferenças
  entre dois RR válidos seguidos, a mesma regra do módulo `hrv`.

No eixo x, a média dos dois; no y, a diferença (sensor-ppg − ECG). Viés = média das
diferenças; limites de concordância = viés ± 1,96 desvio padrão. Os limites são **por
atividade**: as dispersões são muito diferentes, e cada pessoa aparece nas três. Reproduzir,
de `analise/`: `uv run python -m analise.bland_altman` (tabela e figura).

![Bland-Altman por atividade, BPM do picos, BPM da FFT, SDNN e RMSSD contra o ECG](../../../assets/bland_altman.png)

**Sentado (resultado principal, 22 registros):**

| Grandeza | Viés | Limites de concordância (95%) |
|---|---|---|
| BPM do picos | +0,09 bpm | −1,0 a +1,2 bpm |
| BPM da FFT | −0,09 bpm | −0,28 a +0,11 bpm |
| SDNN | +2,9 ms | −14,4 a +20,2 ms |
| RMSSD | +3,1 ms | −12,2 a +18,3 ms |

Sentado, o BPM concorda com o ECG de −1,0 a +1,2 bpm, e o HRV tem viés de ~3 ms. Os
limites do HRV são puxados por um registro, o `s17_sit` (SDNN 98 contra 57 ms, RMSSD 85
contra 52 ms), de perfusão baixa (ver [qualidade](../qualidade/)), que também é o pior
no [estudo da fase do filtro](../filtro/): ali o problema é o sinal. Sem ele, os outros
21 ficam dentro de ±12 ms (e o BPM do picos dentro de ~0,3 bpm). O BPM da FFT tem limites estreitos porque
aqui ele é a média de 60 s de saídas; saída a saída o erro é maior (p95 de 6,7 bpm, na
página do [espectral](../espectral/)).

**Andando e correndo (limite do método, 22 registros cada):**

| Atividade | Grandeza | Viés | Limites de concordância (95%) |
|---|---|---|---|
| Andando | BPM do picos | +0,8 bpm | −17,4 a +19,0 bpm |
| Andando | BPM da FFT | −1,0 bpm | −29,6 a +27,6 bpm |
| Andando | SDNN | +64 ms | −85 a +213 ms |
| Andando | RMSSD | +81 ms | −68 a +229 ms |
| Correndo | BPM do picos | +0,5 bpm | −2,6 a +3,6 bpm |
| Correndo | BPM da FFT | −2,9 bpm | −15,1 a +9,4 bpm |
| Correndo | SDNN | +20 ms | −30 a +70 ms |
| Correndo | RMSSD | +37 ms | −39 a +112 ms |

**O que isso mostra:** o sensor-ppg é para uso portátil, e com movimento o método não
segura. O movimento do braço e do dedo põe no sinal oscilações na mesma faixa do pulso;
o filtro não tem como separá-las, e o detector de picos às vezes as marca como
batimento. Correndo, o BPM médio de 60 s do picos ainda fica em −2,6 a +3,6 bpm. Andando,
o viés é pequeno só porque os erros de pessoas diferentes se cancelam: registro a
registro, o erro chega a ~30 bpm (picos) e ~50 bpm (FFT), com limites de ±18 bpm no
picos. O HRV fica inútil: os RR falsos inflam o SDNN e o RMSSD. Quanto mais RR falsos,
maior o valor medido; por isso, nos gráficos de HRV, os pontos sobem em diagonal (o eixo
x é a média, que o valor inflado também puxa), e não porque o erro cresça com o HRV de
verdade. Os limites de ±1,96 DP com movimento são só ilustrativos: as diferenças do HRV
são quase todas positivas e não simétricas. Andando é pior que correndo
nestes dados. Nenhum registro foi tirado da conta.

**Com o detector de movimento: o caso com movimento é vetado, não corrigido.** O detector
de movimento pelo acelerômetro (PR #157, **ainda não está na `main`**; o que segue vale
com ele aplicado) liga uma flag quando a energia do movimento passa de 0,010 g; com ela
ligada, a `qualidade` julga o sinal não usável e a tela mostra "SINAL RUIM: NAO MEXA" no
lugar do BPM, sem HRV. Rodado sobre o acelerômetro dos mesmos registros e trechos
(`uv run python -m analise.movimento_validacao`, no #157):

| Atividade | Flag de movimento ligada (fração dos 60 s) |
|---|---|
| Sentado | 0% na mediana (de 4 a 25% em 4 dos 22 registros) |
| Andando | 100% nos 22 registros |
| Correndo | 100% nos 22 registros |

Ou seja, os registros andando e correndo, onde o erro é grande (RMSSD com viés de
+81 ms andando), são **todos reconhecidos como movimento, e o resultado não é
mostrado**. O acelerômetro **descarta, não corrige**: não sobra trecho sem movimento
nesses registros para medir de novo, então o erro não diminui, a medida some. Se a flag
for ignorada, o erro andando continua o da tabela acima. Sentado, tirar os trechos com
flag não muda os limites (RMSSD de −12,2 a +18,3 ms nos dois casos). Ressalvas do #157:
o limiar foi calibrado com o acelerômetro do PhysioNet, que é de outro módulo (no
pulso), e o teste na placa, com o MPU6050, foi curto.

Os 66 juntos (só como contexto): BPM do picos com viés de +0,45 bpm e limites de −10,1
a +11,0 bpm; RMSSD com viés de +40 ms e limites de −74 a +154 ms.

### Picos × FFT, contra o ECG

Os dois módulos recebem o mesmo `filtrado_ir` (os mesmos 15 registros, 60 s a partir
de 30 s) e são lidos nos mesmos instantes: os do [espectral](../espectral/), um por
segundo, no fim de cada janela de 8 s (com o `PPG_ATRASO_AMOSTRAS` descontado). O
`bpm_picos` é o último que o módulo tinha emitido até ali (média dos 8 últimos RR
válidos, segurada entre batimentos); o do ECG é `60 / média dos RR` na mesma janela de
8 s. Reproduzir, de `analise/`: `uv run python -m analise.comparacao_bpm` (tabela por
registro) e `--figura` (a figura abaixo).

![BPM por picos e pela FFT contra o ECG em s1_sit, s1_run e s2_walk, com o erro de cada um](../../../assets/comparacao_bpm.png)

Mediana dos registros de cada atividade (5 por atividade), coluna a coluna, **picos / FFT**.
A coluna de válidos também é mediana: ela esconde o `s2_walk` (abaixo).

| Atividade | Erro mediano, janela de 8 s (bpm) | Erro p95 (bpm) | Erro contra a FC do ECG suavizada em 5 RR, melhor atraso (bpm) | Atraso (s) | Estabilidade (bpm) | Válidos (%) |
|---|---|---|---|---|---|---|
| Sentado | 0,30 / 0,73 | 1,08 / 2,59 | 0,54 / 0,32 | 3,5 / 4,0 | 0,57 / 0,84 | 100 / 100 |
| Andando | 0,86 / 1,02 | 2,20 / 3,22 | 0,77 / 0,36 | 3,5 / 4,0 | 0,84 / 0,81 | 94 / 100 |
| Correndo | 0,72 / 0,82 | 2,60 / 2,69 | 0,65 / 0,36 | 4,0 / 4,0 | 0,75 / 0,77 | 100 / 100 |
| **Todos (15)** | **0,71 / 0,84** | **2,13 / 2,91** | **0,64 / 0,36** | **3,5 / 4,0** | **0,70 / 0,81** | **100 / 100** |

Com todos os instantes dos 15 registros juntos (e não a mediana dos registros), o p95
do erro é 4,42 bpm no picos e 3,56 na FFT (a cauda do picos vem do `s2_run`), e o picos
tem BPM em 91% dos instantes, a FFT em 99,6% (o mesmo 99,6% da tabela da janela, no [espectral](../espectral/)).

- **Erro, e a referência importa:** a ordem dos dois depende de contra o que se mede.
  Contra `60 / média dos RR` na janela de 8 s, alinhada no fim da janela, o picos erra
  menos (0,30 contra 0,73 bpm sentado) em 12 dos 15 registros; nos três do `s2` é o contrário. Contra a FC do ECG
  suavizada em 5 RR, no melhor atraso de cada método, a FFT erra menos na mediana de
  cada atividade (0,36 contra 0,64 bpm no geral). As duas referências são médias de RR,
  com janela e alinhamento diferentes (a segunda ainda escolhe o atraso que favorece
  cada método); os números não dizem qual delas é a FC "verdadeira". Em qualquer das
  duas, os dois ficam abaixo de ~1 bpm na mediana dos registros (registro a registro, o
  picos chega a 1,7 a 4,6 bpm nos três do `s2`).
- **Atraso:** quantos segundos antes do fim da janela o BPM mais combina com a
  frequência cardíaca instantânea do ECG (passo de 0,5 s). O da FFT é metade da janela
  (4 s). O do picos é parecido (~3,5 s): ele é a média dos 8 últimos RR. **Não é o atraso
  que separa os dois.** O do picos varia mais de um registro para outro (de 2,5 s até o
  fim da grade de 8 s); no `s2_walk` e no `s2_run`, em que ele erra, o atraso não é identificável.
- **Estabilidade:** mediana de \|BPM[k] − BPM[k−1]\| entre saídas de 1 s. O próprio ECG,
  na mesma janela, varia 0,53 bpm de um segundo para o outro; o picos fica em 0,70 e a
  FFT em 0,81, ou seja, as duas tremem pouco além do coração.
- **Válidos:** o picos só dá BPM com ritmo regular (6 de 8 RR bons); a FFT dá sempre que
  o pico concentra 30% da potência da banda. Em movimento o picos fica sem BPM em parte
  do tempo (`s2_walk` 23%, `s3_run` 75%, `s3_walk` 79%); a FFT, em 94% ou mais.
  Os primeiros instantes também entram: o picos precisa de 8 batimentos, 6 deles com RR bom.

**O que a média esconde:** em `s2_walk` a FFT dá BPM válido o tempo quase todo e erra
feio quando o artefato de movimento passa o pulso (44 a 86 bpm em 5 instantes, contra ~133 do ECG, p95
de 49,7 bpm). O picos recusa o ritmo (`valido = false`) em boa parte do registro (fica
com BPM só 23% do tempo) e escapa desses erros grandes. Mas o que ele entrega ali é pior
que a FFT nos mesmos instantes: nos 12 em que os dois têm BPM, o picos erra 2,66 bpm na
mediana (p95 8,3) e a FFT 0,70 (p95 2,7). E no `s2_run` o picos fica válido o tempo todo
e lê baixo (~132 contra ~136 bpm do ECG, erro mediano 4,55 bpm; ele perde ~20 dos 136
batimentos). A FFT também lê baixo ali (~133, erro mediano 2,89), então o problema é do
sinal com movimento, não só do picos. A regularidade dos RR recusa
parte dos trechos com artefato, mas não todos; o resto é com a `qualidade`. Nos outros
registros em que o picos fica sem BPM parte do tempo (`s3_walk`, `s3_run`, `s4_walk`),
ele continua melhor que a FFT nos instantes em comum (o script imprime essa conta).

**O que esta comparação não inclui:** é módulo contra módulo, sem a `qualidade`. O que a
tela mostra passa ainda pela decisão do BPM confiável, que esconde mais instantes em
movimento. O "erro" usa a janela de 8 s da FFT como referência para os dois; o picos é
a média dos últimos 8 RR (3,5 a 7 s), então parte do erro dele é esse descasamento de
janela.

**Conclusão:** o `bpm_picos` fica como o BPM do produto (a tela só o mostra quando a
`qualidade` concorda): com erro abaixo de ~1 bpm na mediana dos registros, parado ou em movimento (no `s2`, de
1,7 a 4,6 bpm) (qual dos dois é mais
exato depende da referência, acima). Ele recusa
parte dos trechos com artefato, mas não todos (`s2_walk`, `s2_run`); quem decide o que vai
para a tela é a `qualidade`. A FFT fica como referência independente, fora da decisão da tela, que não depende
de achar cada batimento.


### Placa com a fonte falsa

```bash
cmake --preset Debug -DBANCADA_PICOS=ON
cmake --build --preset Debug
```

Na partida, a placa passa os 40 s do `s3_sit` (o filtrado da fonte falsa, o
mesmo vetor do teste no PC, com a corcova do FIR) pelo `picos.c` e confere
`n_pico`, `rr_valido` e `bpm_valido` exatos e `fracao`, `rr_ms` e BPM com a
tolerância do vetor:

```text
# bancada picos: 47 batimentos (esperado 47), 0 fora da tolerancia, erro max ... milesimos
# bancada picos: ciclos por amostra med ... max ... (orcamento 9600): OK
```

**Orçamento:** 1% da CPU por amostra a 100 Hz, ou seja, 96 MHz / 100 Hz /
100 = 9 600 ciclos. O detector faz poucas contas por amostra (envelope e um
máximo local); a parábola e o RR só rodam nos candidatos.

**Resultado na placa** (STM32F411, Debug `-O0`, 21/11/2026):

```text
# bancada picos: 47 batimentos (esperado 47), 0 fora da tolerancia, erro max 0 milesimos
# bancada picos: ciclos por amostra med 146 max 1465 (orcamento 9600): OK
```

Os 47 batimentos do `s3_sit` saem iguais aos do Python, inclusive os em que
o candidato pendente troca a corcova pelo pico verdadeiro. O custo médio é de
146 ciclos por amostra (1,5% do orçamento); o máximo, ~1 500, é a amostra em
que um candidato faz a parábola ou um batimento sai.

### Sensor real

O firmware passa cada filtrado pelo picos e, a cada batimento, manda uma linha
`p,n_pico,fracao,rr_valido,rr_ms,bpm_valido,bpm`. A captura grava essas linhas
em `_picos.csv`, e o Python roda o mesmo detector sobre o `_filtrado.csv` da
placa e compara. O `_filtrado.csv` só sai com `-DSERIAL_COMPLETA=ON`:

```bash
uv run python -m analise.captura COM3 --segundos 60   # e aperte o reset da placa
uv run python -m analise.picos --confere dados/sensor_<data>_<hora>.csv
```

**Capture desde o boot:** abra a captura e só então resete a placa (botão ou
`STM32_Programmer_CLI -c port=SWD -rst`), pra o primeiro `n` do filtrado ser 0.
Aí o Python vê o mesmo filtrado que a placa desde o começo e tudo tem que
bater: instantes (tolerância de 0,15 amostra, porque o Python roda sobre o
filtrado com 2 casas), RR (2 ms), `rr_valido` e BPM (0,1 bpm). A única
exceção é um RR a menos de 2 ms de uma fronteira (300 ou 2000 ms, ou 0,7 e
1,4 vez o RR típico): as 2 casas podem virar a decisão, e o RR típico (média
móvel) e a janela de 8 RR do BPM ficam diferentes por alguns batimentos; o
`--confere` mostra essas diferenças como "na borda".

Capturando no meio, o Python começa do zero: ele precisa de vários batimentos
(e às vezes nunca chega, se pegar um batimento falso no começo) pra ter o
mesmo RR típico e os mesmos 8 RR da placa. Então só os instantes e o RR entram
no OK, depois de 10 s (pro envelope); `rr_valido` e BPM saem só como
informação. Numa placa simulada no PC (o `picos.c` com as linhas `p,` do
`main.c`), os 42 registros do PhysioNet deram OK desde o boot e em 126 janelas
começando no meio.

Sem ECG na placa, o BPM é conferido a olho contra o pulso (ou um oxímetro).
A linha `p,` chega uns 1,3 s depois do pulso de verdade: 1 s do atraso do
filtro, 0,3 s do candidato pendente.

**Resultado com o sensor** (dedo parado no MAX30102, 60 s desde o boot, 21/11/2026):

```text
captura desde o boot: 70 batimentos da placa, 70 casados, 0 só na placa, 0 só no Python
erro máximo: instante 0.0378 amostra, rr 0.39 ms, bpm 0.01; rr_valido diferente em 0 (+0 na borda da faixa), bpm_valido em 0
BPM mediano 78.3: OK
# picos: ciclos med 162 max 1500 (orcamento 9600)
```

Nenhuma amostra perdida na captura. Todos os batimentos da placa casam com
os do Python (erro de instante abaixo de 0,04 amostra, 0,4 ms), com o mesmo
`rr_valido` e o mesmo BPM. Os ciclos com o sensor são os da bancada.

**O que isso valida e o que não valida.** O `--confere` mostra que a placa
detecta **igual ao Python**: o porte e a cadeia estão certos. Ele não mostra
que os batimentos são **reais**. Nessa captura, só 49% dos RR saíram válidos,
com intervalos de 300 ms misturados a outros de 1 600 ms, e o BPM de 78 estava
inflado por picos falsos. Olhando o sinal cru depois (na validação do HRV), o
pulso mal aparecia: a autocorrelação ficava em 0,1 a 0,4, quando um PPG bom
passa de 0,7.

A causa é a montagem: no módulo verde "MAX30100/30102", os capacitores e
reguladores em volta do sensor são mais altos que a janela dele. Com o dedo
apoiado de leve, ele não encosta na janela e o pulso some. Pressionando, o
pulso aparece (autocorrelação de 0,5 a 0,6, ritmo estável a ~70 bpm em 20 s;
em 2 min, o BPM ficou em 72 a 74 depois do primeiro minuto), mas ninguém
segura a pressão constante por minutos. Subir a corrente dos LEDs (7,2 → 12,6
mA) não ajudou, e as tensões do módulo estavam dentro da folha de dados.
**O projeto precisa de um suporte que segure o dedo sobre o sensor com pressão
leve e constante** (como um oxímetro de dedo). Com ele, esta captura deve ser
refeita conferindo o BPM contra uma referência (oxímetro ou relógio).
