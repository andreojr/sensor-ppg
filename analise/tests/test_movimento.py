"""O protótipo do detector de movimento (mesmas regras do C: testes/movimento)."""

import numpy as np

from analise import movimento


def test_parado_em_qualquer_orientacao_nao_e_movimento():
    rng = np.random.default_rng(0)
    for u in ([0, 0, 1], [0.6, 0, 0.8], [-0.48, 0.64, -0.6]):
        acel = np.outer(1 + 0.001 * rng.standard_normal(500), u)
        en, fl = movimento.detecta(acel)
        assert not fl.any()
        assert np.nanmax(en) < 0.003


def test_energia_e_desvio_da_magnitude():
    t = np.arange(400) / movimento.FS_HZ
    mag = 1.0 + 0.2 * np.sin(2 * np.pi * 2.0 * t)
    en = movimento.energia(mag)
    assert np.isnan(en[: movimento.JANELA - 1]).all()
    assert abs(en[-1] - 0.2 / np.sqrt(2)) < 0.002


def test_flag_espera_dois_segundos_depois_de_cair():
    en = np.concatenate([np.full(150, 0.05), np.full(400, 0.001)])
    fl = movimento.flag(en)
    assert fl[:150].all()
    ultimo = int(np.flatnonzero(fl).max())
    assert ultimo == 150 + movimento.ESPERA - 2  # desliga na ESPERA-ésima amostra calma
    assert not fl[ultimo + 1 :].any()


def test_captura_le_a_linha_m():
    from analise import captura

    assert captura.le_movimento("m,1250,1,0.123\n") == (1250, 1, 0.123)
    assert captura.le_movimento("m,1250,1\n") is None
    assert captura.le_movimento("t,1,0,0\n") is None
