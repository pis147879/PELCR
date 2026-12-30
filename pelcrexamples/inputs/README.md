# Grafi GML di COMBUSTION (2001-2004)

I grafi scritti a mano o prodotti da `lambda2gml` per le versioni di PELCR che si chiamavano ancora
COMBUSTION. Vengono da `marco.live/PROGRAMS/COMBUSTION/INPUTS` sul Mac di Marco (copie del 6 luglio 2001,
tranne `expnew`, `exp4` ed `exp5` del 25 marzo 2004). Gli stessi file di exp stanno anche in
`PROGRAMS/newcombustion.Bsend.GML`, la versione con `MPI_Bsend` del 2004: `expexp3bis` e' identico a meno
dell'a capo finale. I contenuti sono copiati byte per byte; cambiano solo alcuni nomi (sotto).

PELCR non apre un `.gml` da solo: lo carica il comando `#gml` dentro un `.plcr`. Per ogni `x.gml` c'e' un
`x.plcr` di due righe (`#gml "inputs/x.gml"` e `#quit ;`). Il percorso e' relativo a `pelcrexamples`:

Dal 2026-12-30 ADDREV e hold sono attivi per default: `make run FILE=inputs/x.plcr` è la configurazione "ADDREV +
hold" della tabella; per i pesi atomici `PELCR_REV=0 PELCR_HOLD=0`, per ADDREV senza hold `PELCR_HOLD=0`.

```
make run FILE=inputs/expexp3bis.plcr
PELCR_REV=0 PELCR_HOLD=0 make run FILE=inputs/dd4.plcr
scripts/prova-inputs.sh                                    # tutti, con rev0, rev e hold
GRAPHS="expexp3bis expnew dd4" LIMIT=600 scripts/prova-inputs.sh
```

## Formato

Ogni arco ha un'etichetta di tre segni seguiti dal peso (`io.c`, `GML_edge_det`):
1. `+` arco IN, `-` arco OUT (verso il pozzo freddo);
2. `+` polarita' LEFT, `-` RIGHT;
3. `+` il bersaglio sul lato LEFT, `-` RIGHT.

Il peso e' una parola di `p`, `q`, `w(i,l)` (generatore i con lift l) e `!n` (lift degli elementi che seguono),
`1` l'identita'. Un arco con `comment "OUT"` e' l'uscita del termine.

## La famiglia exp (ELL)

Reti di prova della logica lineare elementare scritte a mano (creator "marco"), con la codifica di
M. Pedicini, *Remarks on Elementary Linear Logic*, ENTCS 3 (1996): interi int = ∀α.!(α⊸α)⊸!(α⊸α), Mult fatta di
soli assiomi (composizione), Mult₂ = Mult tagliata con 2, Ite : int_A ⊗ !Γ ⊗ Δ ⊸ !A, λx.2^x = Ite(Mult₂, 1); la
torre di esponenziali di altezza k si ottiene tagliando λx.2^x con se stessa k volte.

- `expexp3`: l'EXP3 del PPDP 2000 (le figure dell'articolo si chiamano `expexp3.incoming.*.ps`).
- `expexp3bis`: secondo Marco e' l'EXP3 del TOCL (Pedicini, Quaglia, *PELCR: Parallel Environment for Optimal
  Lambda-Calculus Reduction*, ACM TOCL 2007), Ite(Mult₂, 1, Ite(Mult₂, 1, Ite(Mult₂, 1, 4))) = 2^(2^(2^4)).
- `exp`, `exp2`, `expnew` (in INPUTS `exp.new`), `expold` (`exp.old`), `exp4`, `exp5`, `expexp`, `expexp2`:
  varianti e taglie diverse della stessa costruzione.
- `f2_4` (`f2.4`), `f22_4` (`f22.4`), `f5`, `pred2`: altre funzioni sugli interi (nomi originali, contenuto non
  documentato).
- `2I_asperti` (`2I.asperti`): 2 I scritto a mano.

## I grafi dd (da `lambda2gml`)

- `dd4`: (δ)(δ)4, il DD4 del PPDP e del TOCL (oltre 1,5 milioni di nodi finali con pesi atomici, come nel TOCL).
- `d4`, `dd`, `ddp`: termini piccoli; `dd` non ha un arco OUT ed e' Ω = (δ)δ: non termina.
- `dd2IIp` (`dd2II+`), `dd3II`, `dd3IIp` (`dd3II+`), `dd4II`, `dd4IIp` (`dd4II+`), `dd5II`, `dd5IIp` (`dd5II+`):
  (δ)(δ)n I I. Le versioni con e senza `+` differiscono in due etichette, dove stanno i prefissi `qq` delle due
  I: senza `+` dd4 I I e dd5 I I finiscono in poche migliaia di composizioni, con `+` non finiscono, come i
  dd-n I I scritti come termini (`pelcrexamples/dd3II.plcr` ...). Probabilmente una delle due versioni collega
  male le I; da verificare.
- `dd4I1`, `dd5I1`, `dd5Iq`: (δ)(δ)n applicato ad altri argomenti.
- `dd2ppp` (`dd2+++`), `dd3ppp` (`dd3+++`): (δ)(δ)2 e (δ)(δ)3 con le uscite marcate.
- `garb`: prova della spazzatura.
- `dd2`, `dd20_0` (`dd20.0`): grafi scaricati da una versione precedente ("Iteration n.0"), `dd2p` (`dd2+`),
  `duedidue`: etichette senza i tre segni. Formato precedente: oggi non si leggono.

## Misure (cloud, 1 rank, PELCR del 2026-12-30, `scripts/prova-inputs.sh` con limite di 30 s)

Composizioni con pesi atomici (`PELCR_REV=0`), con ADDREV (`PELCR_REV=1`) e con ADDREV e hold; famiglie e
nodi finali; la catena critica e il parallelismo medio (azioni / livelli della catena) vengono da una copia
strumentata che non e' nel repo.

| grafo | atomico | ADDREV | + hold | famiglie | nodi finali | catena critica (atomico / hold) | parallelismo (atomico / hold) |
|---|---:|---:|---:|---:|---:|---:|---:|
| expexp3bis | 1.400.644 | 1.400.479 | 1.400.430 | 72 | 2 | 65.592 / 65.590 | 29 / 29 |
| expnew | 247.586 | 191.289 | 191.202 | 59 | 31.257 | 3.167 / 3.165 | 91 / 63 |
| expexp3 | 881 | 846 | 843 | 28 | 2 | 44 / 41 | 59 / 58 |
| exp | 846 | 738 | 722 | 38 / 20 | 4 | 15 / 17 | 116 / 82 |
| exp2 | 427 | 399 | 394 | 17 | 23 | 22 / 21 | 54 / 49 |
| f22_4 | 1.793 | 1.793 | 1.793 | 7 | 163 | 6 / 6 | 195 / 168 |
| 2I_asperti | 23 | 23 | 23 | 2 | 6 | | |
| dd4 | 2.268.662 | 155.686 | 36.344 | 19 | 1.581.220 / 99.318 / 11.982 | 1.372 / 295 | 3.284 / 147 |
| dd5I1 | 5.554.861 | 57.083 | 44.309 | 31 | 100 / 73 / 86 | 7.824 / 535 | 1.401 / 145 |
| dd5II | 21.698 | 5.673 | 3.046 | 10 | 100 / 69 / 91 | 7.819 / 613 | 4 / 7 |
| dd4II | 2.544 | 1.363 | 1.008 | 9 | 59 / 42 / 59 | 689 / 104 | 6 / 13 |
| dd3ppp | 13.237 | 3.257 | 2.371 | 12 | 7.126 / 1.133 / 669 | 128 / 47 | 195 / 66 |
| dd2IIp | 2.076 | 712 | 719 | 10 | 4 / 5 / 5 | | |
| dd2ppp | 497 | 419 | 380 | 7 | 83 / 53 / 48 | | |
| d4 | 347 | 343 | 309 | 5 | 52 / 41 / 62 | 8 / 8 | 51 / 38 |
| dd4I1 | 89 | 89 | 84 | 2 | 29 / 29 / 32 | | |
| garb | 49 | 49 | 49 | 0 | 25 | | |
| ddp | 22 | 22 | 22 | 1 | 0 | | |

- Oltre 30 s nel cloud (7 GB di memoria; `expexp` ed `exp4` li superano in circa 35 s): `exp4`, `exp5`,
  `expexp`, `expexp2`, `f5`, `dd3II`, `dd3IIp`, `dd4IIp`, `dd5IIp`, `dd` (Ω). Vanno provati sul Mac o su iulia.
- Vanno in crash: `expold`, `f2_4`, `pred2` in `EotArrival`, `dd5Iq` in `NodeCombustion` (due archi OUT, uno di
  peso `w(0,1)`). La versione del 2006 (`pelcr_SP`) esegue `expold` (162 nodi combusti, 6 famiglie, 2 nodi
  finali): e' un difetto di oggi da capire.
- Sulle reti di ELL ADDREV non cambia quasi nulla (expexp3bis: −0,02 %): non ci sono catene unarie da comporre,
  il lavoro e' tutto geometrico. Su dd4 toglie un fattore 15 senza hold e 62 con hold.
- La catena critica di expexp3bis e' lunga quasi esattamente 2^16 = 65.536 livelli: il numero di iterazioni
  diventa profondita', e il parallelismo medio resta 29.
