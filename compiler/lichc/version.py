"""Versiones de Lich:  MAYOR.MENOR.PARCHE Canal.N

    0.3.0 Alpha.0      0.3.0 Beta.2      1.0.0 RC.1      1.0.0 Stable.0      1.2.0 LTS.3

El número (MAYOR.MENOR.PARCHE) sigue SemVer. El canal indica la madurez y
el último número cuenta las compilaciones publicadas dentro de ese canal.
"""
import os
import re

CHANNELS = ["Canary", "Pre-alpha", "Alpha", "Beta", "RC", "Stable", "LTS", "EOL"]

INFO = {
    "Canary": ("compilación diaria automática; puede romperse en cualquier momento", "35"),
    "Pre-alpha": ("funciones incompletas; sólo para quien desarrolla Lich", "35"),
    "Alpha": ("funciones nuevas listas para probar; puede haber cambios incompatibles", "33"),
    "Beta": ("funciones cerradas; se corrigen errores antes de estabilizar", "33"),
    "RC": ("candidata a versión estable; sólo arreglos críticos", "36"),
    "Stable": ("versión estable recomendada para proyectos reales", "32"),
    "LTS": ("soporte extendido: 2 años de arreglos de seguridad y errores", "32"),
    "EOL": ("fin de soporte: ya no recibe arreglos; actualiza a una versión nueva", "31"),
}

_RE = re.compile(r"^\s*(\d+)\.(\d+)\.(\d+)(?:[ -]+([A-Za-z-]+)(?:\.(\d+))?)?\s*$")


class Version:
    def __init__(self, major, minor, patch, channel="Stable", build=0):
        self.major, self.minor, self.patch = major, minor, patch
        self.channel = normalize_channel(channel)
        self.build = build

    @property
    def number(self):
        return f"{self.major}.{self.minor}.{self.patch}"

    def __str__(self):
        return f"{self.number} {self.channel}.{self.build}"

    def semver(self):
        """Forma compatible con herramientas (package.json, nombres de archivo)."""
        return f"{self.number}-{self.channel.lower()}.{self.build}"

    def numeric(self):
        """Forma numérica de 4 partes para ejecutables de Windows."""
        return f"{self.major}.{self.minor}.{self.patch}.{self.build}"

    def rank(self):
        return CHANNELS.index(self.channel)


def normalize_channel(name):
    for ch in CHANNELS:
        if ch.lower().replace("-", "") == str(name).lower().replace("-", "").replace("_", ""):
            return ch
    raise ValueError(f"canal desconocido '{name}' (usa: {', '.join(CHANNELS)})")


def parse(text):
    m = _RE.match(text or "")
    if not m:
        raise ValueError(f"versión inválida '{text}'")
    ch = m.group(4) or "Stable"
    return Version(int(m.group(1)), int(m.group(2)), int(m.group(3)), ch, int(m.group(5) or 0))


def read(root):
    try:
        with open(os.path.join(root, "VERSION"), encoding="utf-8") as f:
            return parse(f.read())
    except (OSError, ValueError):
        return Version(0, 0, 0, "Pre-alpha", 0)


def write(root, v):
    with open(os.path.join(root, "VERSION"), "w", encoding="utf-8", newline="\n") as f:
        f.write(str(v))
