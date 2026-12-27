# PELCR vs HVM (cloud, 2026-12-12)

Versioni: PELCR `addrev-frontend` 0882246 (-O2, processo singolo, `PELCR_REV=1` e `0`);
HVM4 HEAD 6defdfc (pre-launch, runtime **sequenziale**, `clang -O2`); HVM2 2.0.22 + Bend 0.2.38 (`cargo install hvm bend-lang`).
Macchina cloud con 8 GB; limite di 5 GB di RSS per esecuzione (3 GB per HVM4, 2,5 GB per i test dd), timeout di 60 s.

## 1. Famiglia dd (autoapplicazione δ = λx.(x)x)

| termine | atteso | HVM4 | HVM2/Bend | PELCR |
|---|---|---|---|---|
| `two(two)`, stessa definizione | 4 | collapse: `λa.λb.a` (**sbagliato**); SNF: oltre 2,5 GB | `<Invalid>` in readback | ok |
| δ 2 | 4 | collapse: segfault; SNF: oltre 2,5 GB | errore | ok |
| dd2 = δ(δ 2) | 256 | collapse: segfault; SNF: assert fallito | OOM | ok (NF 256, 14 famiglie) |
| dd2 not true | true | output spazzatura con variabili libere, poi segfault | OOM | — |
| dd3, dd4, dd5 not true | false, true, false | oltre 2,5 GB in pochi secondi | errore | dd3 e dd4 ok nel cloud; dd5 completo su Mac (211 s, NP 1), godel e iulia; dd6 completo su iulia (128 rank) |

HVM2/Bend rifiuta anche le definizioni globali (`attempt to clone a non-affine global reference`); i test sono stati fatti con i termini scritti inline.
La forma normale di dd5 è 3125^3125: nessun readback in λ-termine esplicito è possibile, e in HVM è la riduzione stessa a essere sbagliata.

Il motivo è documentato:
- HVM1, guide/HOW.md: se cloni di una λ che duplica vengono applicati l'uno all'altro, il comportamento non è definito (esempio: `(g g)` con g = 2).
- Bend 0.2.38, docs/dups-and-sups.md: "a variable should not duplicate another variable that itself duplicates some variables".
- Bend 0.2.38, docs/writing-fusing-functions.md: "Currently hvm is not able to handle operations between church numbers".
- HVM3 accetta solo λ lineari o affini.

## 2. Frammento "ammissibile": ogni occorrenza di un numerale ha una definizione propria, quindi un'etichetta di dup propria

Tutti i risultati di HVM4 sono stati verificati in tre modi:
- la variante `I I` dà `λa.a`;
- la variante `not true` dà la parità corretta;
- i casi piccoli, espansi con collapse (4, 9, 16, 81, 27), sono corretti.

Le colonne PELCR riportano tempo di parete e composizioni; quelle HVM4 tempo di parete e interazioni.

| termine | PELCR REV1 | PELCR REV0 | HVM4 |
|---|---|---|---|
| ((((2)2)2)I)I | 0,43 s / 406 | 0,44 s / 519 | 0,003 s / 50 |
| (((3)3)I)I | 0,43 s / 440 | 0,44 s / 512 | 0,003 s / 49 |
| ((((3)2)2)I)I | 0,44 s / 900 | 0,44 s / 3.785 | 0,003 s / 85 |
| (((((2)2)2)2)I)I | 0,54 s / 52.857 | 0,77 s / 840.297 | 0,003 s / 139 |
| (((4)4)I)I | 0,46 s / 1.108 | 0,46 s / 2.372 | 0,003 s / 89 |
| (((5)5)I)I | 0,43 s / 3.512 | 0,43 s / 21.457 | 0,003 s / 141 |
| (((((2)2)2)3)I)I | 20,6 s / 26,6 M (1,17 GB) | oltre 5 GB | 0,003 s / 210 |
| (((((2)2)3)2)I)I | oltre 5 GB | oltre 5 GB | 0,004 s / 442 |
| (((((2)2)3)3)I)I | oltre 5 GB | oltre 5 GB | 0,003 s / 781 |
| ((((3)3)3)I)I | oltre 5 GB | oltre 5 GB | 0,003 s / 313 |
| ((((4)4)4)I)I | oltre 5 GB | oltre 5 GB | 0,003 s / 3.280 |
| ((((((2)2)2)2)2)I)I | oltre 5 GB (53 s) | oltre 5 GB | 0,006 s / 262.380 |
| (((((((2)2)2)2)2)2)I)I | — | — | anche HVM4 supera 3 GB |

Il tempo di PELCR include circa 0,42 s di avvio (MPI). Le unità di misura non sono confrontabili: PELCR conta composizioni di archi, HVM conta interazioni.

## 3. Lettura

- HVM implementa l'algoritmo di Lamping **senza oracolo**: l'etichetta del dup decide staticamente se due nodi si annichilano o commutano. Il risultato è corretto solo se due copie dello stesso duplicatore non si incontrano mai, e il pattern δ viola proprio questa condizione.
- PELCR porta l'oracolo nei pesi di Λ* (i lift !k): è corretto su tutti i termini. Sui termini stratificati, però, quasi tutto il costo sta nel bookkeeping, e PELCR esplode in memoria dove ad HVM4 bastano da 10² a 10⁵ interazioni.
- Sul parallelismo non c'è confronto possibile: HVM4 è sequenziale, e HVM2 (parallelo) non sa fare l'esponenziazione di Church.
- Idea per la roadmap (senza toccare i sorgenti): sui sottotermini di cui si sa che non ci sono scontri di etichette (stratificati, tipabili in EAL) il bookkeeping è evitabile. Per i termini EAL-tipabili la letteratura dà come corretto l'algoritmo astratto (Baillot–Coppola–Dal Lago).

## 4. BOHM 1.1 (asperti/BOHM1.1, 52d826a del 2017; gcc -O2, cloud, 2026-12-12)

BOHM riduce solo fino alla forma normale di testa debole: dd-n da solo costa 19 interazioni (`#<function>`). Per forzare il lavoro ho usato dd-n applicato a `I I` (con `I 7`, usando gli interi di BOHM, il costo è lo stesso e stampa 7).

| termine | BOHM: interazioni / famiglie / regole di ottimizzazione / max index / nodi max / tempo | PELCR (cloud) |
|---|---|---|
| dd2 I I | 136 / 18 / 22 / 4 / 103 / 0,00 s | REV1: 933 composizioni, 18 famiglie |
| dd3 I I | 1.523 / 39 / 373 / 55 / 405 / 0,00 s | oltre 5 GB con REV1 e REV0 (dd3 da solo: 13 k composizioni) |
| dd4 I I | 26.310 / 78 / 6.888 / 770 / 6.993 / 0,00 s | oltre 5 GB |
| dd5 I I | 525.301 / 141 / 137.439 / 12.503 / 150.079 / 0,02 s | — |
| dd6 I I | 11.664.428 / 234 / 3.032.518 / 233.284 / 3.499.275 / 0,90 s (246 MB) | — |

- Le famiglie di BOHM su dd-n I I sono le famiglie di PELCR sulla forma normale di dd-n (14, 34, 72, 134, 226) più n+2. dd2 I I in PELCR ne fa 18, come BOHM.
- Il max index di dd6 è 233.284, oltre 32.767. Con gli indici `short` della versione originale dd5 (12.503) ci stava, dd6 no; il commit del 2017 li ha allargati ("for huge computations short int is not enough for indexes").
- dd3 neg T true false (booleani di Church, forzati con i booleani primitivi): BOHM supera 5,5 GB; con lo stack del reducer di 10 M voci va in segfault. dd2 dà TRUE con 954 interazioni e 38 famiglie. PELCR: dd2 neg T ok (2.296 composizioni, 36 famiglie); dd3 neg T non finisce in 100 s (180 MB).
- Lettura: su dd-n I I il divario sta tutto nelle regole di ottimizzazione (safe operators) di BOHM; PELCR accumula gli unari ed esplode già a dd3. È un buon banco di prova per il lavoro sull'accumulo degli unari.
- Riferimento: A. Asperti, J. Chroboczek, "Safe Operators: Brackets Closed Forever", AAECC 8(6):437–468, 1997, doi:10.1007/s002000050083.

## File

- `t/`: test dd per HVM4 (`run.sh` = esecuzione con limite di RSS).
- `bend/`: test per HVM2/Bend.
- `adm/`: frammento ammissibile.
  - `gen.py` genera i `.hvm` con un'etichetta per ogni occorrenza.
  - `plcr/` contiene gli stessi termini per PELCR.
  - `cmp.sh` e `cmp2.sh` lanciano il confronto; i risultati sono in `cmp.txt` e `cmp2.txt` (cmp2 ripete senza carico concorrente le righe uccise dall'OOM del cloud).
- `cap.sh`: limite generico di tempo e RSS.
