"""Detector de movimento pelo acelerômetro: o protótipo do C (pds/movimento/movimento.c).

Energia = desvio padrão da magnitude |a| (g) nos últimos 100 pontos (1 s a 100 Hz).
Flag: liga quando a energia passa do limiar; desliga depois de 200 amostras (2 s) seguidas
abaixo dele. As mesmas regras e constantes do C.
"""

from __future__ import annotations

import numpy as np

FS_HZ = 100
JANELA = 100
LIMIAR_G = 0.010
ESPERA = 200


def energia(mag: np.ndarray) -> np.ndarray:
    """Desvio padrão (população) de cada janela de JANELA pontos; NaN até a janela encher."""
    mag = np.asarray(mag, float)
    saida = np.full(len(mag), np.nan)
    for i in range(JANELA - 1, len(mag)):
        saida[i] = mag[i - JANELA + 1 : i + 1].std()
    return saida


def flag(en: np.ndarray, limiar: float = LIMIAR_G, espera: int = ESPERA) -> np.ndarray:
    """Flag de movimento por amostra (False enquanto a janela não encheu)."""
    saida = np.zeros(len(en), bool)
    mov, calmo = False, 0
    for i, e in enumerate(en):
        if np.isnan(e):
            continue
        if e > limiar:
            mov, calmo = True, 0
        elif mov:
            calmo += 1
            if calmo >= espera:
                mov = False
        saida[i] = mov
    return saida


def detecta(acel_g: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """(energia, flag) de um vetor (n, 3) de aceleração em g, já a FS_HZ."""
    en = energia(np.linalg.norm(acel_g, axis=1))
    return en, flag(en)
