#!/usr/bin/env python3
"""Punto de entrada del compilador de Lich:  python lich.py <comando>"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = False   # guardar el compilador ya traducido (__pycache__): arranque 2x más rápido

from lichc.cli import main  # noqa: E402

if __name__ == "__main__":
    sys.exit(main())
