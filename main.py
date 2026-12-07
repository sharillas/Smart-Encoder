"""
Smart Encoder - ponto de entrada.

Converte videos de qualquer formato para NotchLC (.mov sem audio) e
extrai sempre o audio para um .wav separado.

Execucao a partir do codigo-fonte:
    python main.py
"""
from __future__ import annotations

import sys


def main() -> int:
    try:
        from smart_encoder.app import run
    except Exception as exc:  # pragma: no cover
        print(f"Erro ao importar a aplicacao: {exc}", file=sys.stderr)
        return 1
    run()
    return 0


if __name__ == "__main__":
    sys.exit(main())
