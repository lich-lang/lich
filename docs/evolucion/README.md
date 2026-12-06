# Evolución de Lich: propuestas de mejora (LEP)

Cada cambio importante del lenguaje empieza como una **LEP** (*Lich
Enhancement Proposal*): un documento corto que explica el problema, la
solución propuesta y ejemplos. Así las decisiones quedan registradas y
cualquiera (persona o IA) puede implementarlas de forma coherente.

## Estados

```
Borrador → En discusión → Aceptada → Implementada → Publicada (vX.Y.Z)
                       ↘ Rechazada / Aplazada
```

## Crear una propuesta

```
python tools/lep.py "Título de la mejora"
```

## Índice

| LEP | Título | Estado | Versión |
|---|---|---|---|
| [0001](LEP-0001-genericos.md) | Funciones y structs genéricos | Aceptada | 0.2 |
| [0002](LEP-0002-closures.md) | Lambdas que capturan variables | En discusión | 0.3 |
| [0003](LEP-0003-enums-con-datos.md) | Enums con datos y `Option`/`Result` | Aceptada | 0.2 |
| [0004](LEP-0004-destructores.md) | Destructores automáticos (`drop`) | En discusión | 0.3 |
