# Termini in sintassi Lean 4

Il frontend Lean di PELCR (`lean.fl`, `lean.y`, `h/lean.h`) legge i file `.lean` aperti con `#open` e
costruisce i termini con gli stessi costruttori del linguaggio di PELCR (`parser.y`), nello stesso ordine:
un termine scritto in Lean dà lo stesso grafo iniziale dello stesso termine scritto in `.plcr`.

```
make run FILE=lean/dd2.lean                       # come make run FILE=dd2.plcr
make nf  FILE=lean/two-ab.lean                    # forma normale, anche in sintassi Lean
make nf  LEANEXPR='(fun f x => f (f x)) (choice a b)'
make nf  FILE=lean/two-ab.lean BACKEND=localhost:7070
make test-lean [BACKEND=host:porta]               # ogni lean/<nome>.lean contro il suo gemello .plcr
```

## Il frammento (termini puri e choice, come il backend)

| Lean 4 | PELCR |
|---|---|
| `fun x y => t`, `λ x => t`, `fun x ↦ t` | `\x.\y.t` |
| `fun (x : T) => t`, `{α : Type}`, `⦃α⦄`, `[Inhabited α]` | tipi saltati, binder impliciti cancellati |
| `f a b`, `f <| a`, `f $ a`, `a \|> f`, `f a fun x => t` | `((f)a)b`, `(f)a` |
| `(t : T)` | `t` |
| `let x := t; u`, oppure `u` a capo alla colonna del `let` | `let x = t in u` |
| `def f x y := t`, `abbrev f := t` | `#def f = \x.\y.t ;` |
| `#reduce t`, `#eval t` | `t ;` |
| `choice t u` | `[t + u]` |
| `choice t`, `choice` | `\b.[t + b]`, `\a.\b.[a + b]` |
| `#exit` | fine del file |
| `-- …`, `/- … -/` (annidati) | commenti |

- Un nome legato da `fun`, `let` o da un parametro di `def` è una variabile anche se c'è un `def` con lo
  stesso nome (lo scoping di Lean; nel linguaggio di PELCR vince il `#def`). `choice` è la scelta di
  ND-PELCR se non è legata né definita. Ogni altro nome non definito è una variabile libera.
- I comandi fuori dal frammento (`import`, `open`, `universe`, `variable`, `axiom`, `theorem`,
  `namespace`, …) sono saltati fino alla prossima riga che comincia alla colonna 0, con un messaggio nel log.
- Non ci sono: numerali e costanti, `if`, `match`, ricorsione, `have`, `@`, notazioni. Danno un errore
  di sintassi che dice che non sono nel frammento.
- Nessun controllo dei tipi: δ = `fun x => x x` si scrive. Gli esempi tipabili sono scritti per essere
  anche file Lean, con il preludio `PELCR.lean` (`axiom choice`) e `variable` per le variabili libere;
  non sono ancora stati controllati con Lean (vedi l'intestazione di `PELCR.lean`).

## Esempi

Ogni `<nome>.lean` ha un gemello: `../<nome>.plcr`, `../nd/<nome>.plcr` o `<nome>.plcr` qui
(`let-layout`, `pipes`). `make test-lean` confronta forma normale e statistiche; dd3 e dd4 solo le
statistiche (`LEANRUNONLY`), perché la forma normale è troppo grande per il read-back.
