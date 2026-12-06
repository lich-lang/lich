# Versiones y canales

Cada versión de Lich tiene la forma:

```
MAYOR.MENOR.PARCHE  Canal.N
  0  .  3  .  0     Alpha.0
```

* **MAYOR.MENOR.PARCHE** sigue [SemVer](https://semver.org/lang/es/):
  `PARCHE` = arreglos, `MENOR` = funciones nuevas compatibles,
  `MAYOR` = cambios incompatibles.
* **Canal** indica la madurez de esa versión.
* **N** cuenta las compilaciones publicadas dentro del mismo canal
  (`Beta.0`, `Beta.1`, `Beta.2`...).

`lich version` muestra la versión, el canal y lo que significa.

## Los canales

| Canal | Para quién | Garantías |
|---|---|---|
| **Canary** | quien quiere probar lo último cada día | ninguna: compilación automática |
| **Pre-alpha** | quien desarrolla Lich | funciones a medio hacer |
| **Alpha** | curiosos y primeros usuarios | funciones nuevas listas para probar; puede haber cambios incompatibles |
| **Beta** | proyectos personales | funciones cerradas; sólo se corrigen errores |
| **RC** (*Release Candidate*) | probar antes de estabilizar | sólo arreglos críticos |
| **Stable** | proyectos reales | versión recomendada |
| **LTS** (*Long Term Support*) | empresas y proyectos largos | 2 años de arreglos de seguridad y errores |
| **EOL** (*End Of Life*) | — | sin soporte; `lich doctor` avisa para actualizar |

Recorrido típico de una versión:

```
0.3.0 Alpha.0 → Alpha.1 → Beta.0 → Beta.1 → RC.0 → Stable.0 → (LTS.0) → … → EOL.0
```

## Versiones de tus proyectos

Tus proyectos usan SemVer normal en `lich.toml`:

```
lich bump patch      # 1.2.3 → 1.2.4
lich bump minor      # 1.2.4 → 1.3.0
lich bump major      # 1.3.0 → 2.0.0
```

Y puedes exigir una versión mínima de Lich con `lich = ">=0.1"` en
`[package]`.
