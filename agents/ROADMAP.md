# Roadmap

_Ultimo aggiornamento: 2026-12-28. Ramo `speculative-safe` dal 28 dicembre (safe speculativi, sezione sotto).
Branch di lavoro: `addrev-frontend` (9141443 orientamento nei sorgenti, poi il
visore in `agents/visore/`, il frontend Lean, dal 21 dicembre le catene di unari nei sorgenti, dal 24 il frontend
sink, dal 27 `PELCR_HOLD` sperimentale).
I resoconti con tutti i numeri sono nei documenti del progetto claude.ai "PELCR" (`claude/PELCR-*.md`,
elenco in `MEMORY.md`); qui stato e passi aperti._

## In corso

### Safe speculativi sul ramo `speculative-safe` (dal 2026-12-28, MEMORY)

- [x] `spec.patch` di Safe-PELCR portata su 6a52496 (`PELCR_SPEC=1`, spenta): stessa esecuzione, meno passi del
      prodotto (dd2 I I −38 %, 2 2 2 2 I I −57 %, dd4 con hold −5 %); `scripts/prova-spec.sh`.
- [x] Decisione di Marco: la lettera fusa (tipo 7 in `fusion.patch`) convive con `L_RUN`, distinta da un bit
      nel payload. Obiettivo: tempo sequenziale più basso con i safe e speedup fino a NP=256; riferimento dd7.
- [x] iulia, `scripts/prova-spec.sh` (2026-12-28): 50 coppie uguali, identiche al cloud.
- [ ] iulia, la batteria con `PELCR_SPEC=1`: `PELCR_SPEC=1 PELCR_HOLD=1 CLASSES="A B C" NPS="1 2 4 8"
      scripts/test_classes.sh`.
- [x] Su dd-n con hold le parole sono già corte (dd5: 4 lettere, catene in `L_RUN`): la tabella delle fusioni
      ha poco da fondere su dd7. Profilo di dd5 in MEMORY: prodotto 23 %, allocazioni circa 15 %, messaggi
      circa 18 %, statistiche su file 8 %.
- [x] iulia, dd7 con e senza le scritture delle statistiche (2026-12-28, MEMORY): −6 % a 1 rank, nulla oltre
      64; il tempo non inattivo resta circa 63 s per rank da 16 a 256 rank.
- [ ] iulia, dd7 con le opzioni del protocollo di terminazione (patch 0004):
      `for np in 16 64 256; do FILE=dd7.plcr NP=$np REPS=2 MODES=local NOGATE=1 CONFIGS="hold|PELCR_HOLD=1
      h1ms|PELCR_HOLD=1,PELCR_DIE_HOLDOFF=1000 poll|PELCR_HOLD=1,PELCR_DIE_POLL=64
      both|PELCR_HOLD=1,PELCR_DIE_HOLDOFF=1000,PELCR_DIE_POLL=64" scripts/prova-hold.sh; done`. Da guardare: `work
      end` (il tempo vero), `busy s`, `notices`, `recv s`, `iterations`. Confronto local/fsink con `hold` a 64 e 256.
- [x] Il riferimento è il backend (modo standard, non termina mai): dd7 in fsink con il tempo utile, 2026-12-29
      (MEMORY): 284,5 s a NP 1, 408,6 a 16, 329,4 a 64, 316,8 a 256. Lo speedup si calcola su `useful s`.
- [x] iulia, latenza nel ciclo del backend (patch 0005, 2026-12-29, MEMORY): senza pausa dd7 da 398,7 a 206,2 s a
      NP 16 e da 325,1 a 183,8 a NP 64; il lotto più corto non aiuta.
- [x] iulia, pausa adattiva (patch 0006, 2026-12-29, MEMORY): senza pausa dd7 97,3 s a NP 127 (2,9 volte il
      backend a 1 rank); w2000 come spin, w200 no; a 256 rank (SMT) si perde metà del guadagno.
- [x] Profondità e salti della catena critica (cloud, 2026-12-29, MEMORY): dd7 con hold ha un parallelismo medio
      di circa 120; metà dei livelli della catena critica cambia rank, quasi sempre con un EOTADD; le regole di
      piazzamento semplici non cambiano la quota.
- [x] iulia, dove va il tempo di un salto (patch 0007, 2026-12-29, MEMORY): senza pausa a NP 64 un EOTADD da un
      altro rank costa circa 21 µs (viaggio 11,5), un messaggio al rank stesso aspetta 27 µs.
- [x] iulia, messaggi al rank stesso subito in coda e flag di vader (patch 0008, 2026-12-30, MEMORY): NP 127 con
      `PELCR_LOCAL_NOW=1 PELCR_BATCH=64` 102,6 s contro 120,5 di spin nello stesso giro; a NP 64 tutte 120 s.
- [x] iulia, NP 127 (2026-12-30, MEMORY): spin 99,1 s senza flag di vader, 104,0 con; le varianti con
      `PELCR_LOCAL_NOW=1` (lotti di 16, invio immediato, lotti di 64) fra 102,9 e 111,9 s.
- [x] iulia, NP 127, 3 run ciascuna, senza `PELCR_LOCAL_NOW` (2026-12-30, MEMORY): spin 97,7 s, invio immediato
      106,1 (13 % di composizioni in più: l'aggregazione resta), lotti di 16 93,6 (dentro la dispersione).
      `PELCR_LOCAL_NOW` resta spento. Le opzioni del ciclo sono esaurite: restano il costo per azione in parallelo
      e la riduzione di lavoro e profondità (safe, fusione).
- [x] Costo di un'azione in parallelo, profilo su iulia (2026-12-30, MEMORY): a NP 127 `HoldFlush` e `sink_flush`
      prendevano quasi un terzo dei cicli scorrendo tabelle intere a ogni svuotamento; corretto nella patch 0012.
- [x] iulia, dopo la patch 0012 (2026-12-30, MEMORY): `HoldFlush` e `sink_flush` spariti dal profilo, circa il 10 %
      in meno per composizione; spin 95,9 s, b16 94,3 s (dentro la dispersione).
- [x] dd8 a NP 127 (iulia, 2026-12-30, HEAD a9e92c5, fsink, spin, legato ai core, MEMORY): 2.639,6 s, 524 famiglie
      (la serie cubica 14, 34, 72, 134, 226, 354, 524), 19,09 G composizioni, 654,4 GB di picco, protocollo OK.
- [x] dd8 a NP 1 (iulia, 2026-12-30 20:33, MEMORY): 6.850,4 s di tempo utile, 17,67 G composizioni, 432,3 GB.
      Speedup a 127 rank 2,60 senza pausa e 2,64 con lotti di 16 (dd7: circa 3): un termine più pesante scala meno.
- [ ] dd8 (`pelcrexamples/dd8.plcr`, 2026-12-30): stima con hold, crescendo come da dd6 a dd7,
      circa 18 G composizioni, 2 ore circa a 1 rank, 0,5-0,6 TB di memoria (dd7: 19,5 GB a 1 rank, 35-41 GB a 127),
      circa 140 M livelli della catena critica e un parallelismo medio intorno a 140. Riferimento su iulia:
      `FILE=dd8.plcr NP=1 REPS=1 MODES=fsink NOGATE=1 LIMIT=14400 CONFIGS="base|PELCR_HOLD=1" scripts/prova-hold.sh`
      e lo stesso a NP 127 con `CONFIGS="spin|PELCR_HOLD=1,PELCR_SERVE_SLEEP=0"`, legati ai core.
- [x] BOHM senza safe, contro PELCR con e senza ADDREV (cloud, 2026-12-30, MEMORY): sotto, "Safe con generatori fresh".
- [ ] Test generale prima di fissare i default in `addrev-frontend` (Marco): su iulia `scripts/prova-generale.sh`
      (prestazioni, dd5-dd7 a NP 1, 16, 64, 127) e `PELCR_HOLD=1 PELCR_SERVE_SLEEP=0 PELCR_BATCH=16
      CLASSES="A B C" NPS="1 2 4 8 16" scripts/test_classes.sh` (correttezza). Poi decidere: quali default
      (`PELCR_HOLD`, `PELCR_SERVE_SLEEP`, `PELCR_BATCH`) e come portare `speculative-safe` in `addrev-frontend`.
- [x] Test generale, prestazioni (iulia, 2026-12-30, MEMORY): senza pausa meglio a ogni NP > 1, uguale a NP 1; lotti
      di 16 meglio solo in parte e peggio a NP 1. Girato con la mappatura per hwthread dell'ambiente, non legato ai core.
- [ ] Conferma legata ai core, dopo dd8: `FILES=dd7.plcr NPS="64 127" MPIRUNFLAGS="--bind-to core --map-by core"
      CONFIGS="spin|PELCR_HOLD=1,PELCR_SERVE_SLEEP=0 w2000|PELCR_HOLD=1,PELCR_SERVE_SPIN=2000
      spinb16|PELCR_HOLD=1,PELCR_SERVE_SLEEP=0,PELCR_BATCH=16" scripts/prova-generale.sh`. Per il default conta w2000
      (niente pausa per 2 ms dopo l'ultimo passo utile, poi la pausa di 20 µs): il backend non termina mai e con
      `PELCR_SERVE_SLEEP=0` da fermo terrebbe ogni rank al 100 % di CPU; nella batteria della patch 0006 w2000 valeva
      quanto spin.
- [x] Correttezza (godel, 2026-12-30, `PELCR_HOLD=1 PELCR_SERVE_SPIN=2000`, A B C a NP 1-16, REV 0 e 1, MEMORY): 42
      test su 45; i 3 FAIL non vengono dai default (il `crypto.so` sul godel era quello del Mac; due run di stress con
      la riga Result attaccata a quella di un altro rank, corretto in `test_classes.sh`).
- [x] Su godel con il commit dei default, senza variabili e con `crypto.so` ricompilato (2026-12-31,
      `OUTPUT/test-classes/godel-defaults`): 45 test, 0 FAIL.
- [x] Default (patch 0024, 2026-12-30): ADDREV (`PELCR_REV`), hold (`PELCR_HOLD`) e la finestra senza pausa di 2 ms
      del backend (`PELCR_SERVE_SPIN=2000`) attivi per default; `=0` li spegne. Gli script che contavano sui default
      vecchi dicono ora `PELCR_HOLD=0` o `PELCR_SERVE_SPIN=0` dove serve. I lotti di 16 restano un'opzione.
- [x] Chiusura del ramo (2026-12-31): `addrev-frontend` è avanzato fino a `speculative-safe` (7edb46e, il commit dei
      default). Il lavoro successivo (safe con generatori fresh, trasporto pigro) va su un ramo nuovo da
      `addrev-frontend`. Prima: Claude prepara il commit dei default
      (`PELCR_HOLD=1` e `PELCR_SERVE_SPIN=2000`, oppure `PELCR_SERVE_SLEEP=0` se w2000 non regge; lotti di 16 solo
      se confermati e solo con più rank); poi
      `addrev-frontend` avanza fino a `speculative-safe`. dd8 non serve per chiudere.
- [ ] Costo per composizione (dd7 sequenziale): allocatore a blocchi per archi e pesi, prodotto senza
      conversione per le parole corte, meno copie nelle code dei messaggi.
- [x] Portare `fusion.patch` (quarta versione): fatto sul ramo `safe-fresh` come `PELCR_SAFE=1` (2027-01-01,
      sotto "Safe con generatori fresh").
- [ ] Poi su iulia: tempi a 1, 8, 16 rank con e senza fusione, con hold (dd5-dd7, dd3 I I con budget).
- [ ] Dizionario delle voci per coppia di rank (oggi i messaggi portano le parole espanse) e concatenazione
      senza espansione (serve per andare senza limite su 2 2 2 2 I I).

### Safe con generatori fresh (dopo la chiusura di `speculative-safe`, Marco 2026-12-30)

ADDREV inverte l'atomizzazione ma lascia una parola; i safe la riatomizzano su un generatore fresh con il lift
combinato. BOHM senza safe (`NOSAFE=1 scripts/run_bohm.sh`, MEMORY 2026-12-30): 2 2 2 2 I I da 260 a 315.324
interazioni, dd3 I I non finisce; PELCR con ADDREV senza safe: 2 2 2 2 I I da 840.297 a 50.696 composizioni.
Le voci sulla fusione qui sopra passano a questo filone.

- [x] Ramo `safe-fresh` da `addrev-frontend` a 0548608 (Marco, 2026-12-31, su `origin`).
- Piano approvato da Marco il 2027-01-01 (d'accordo anche Codex). Due linee: (1) safe con generatori fresh: ADDREV
  riunisce le catene unarie in una parola, i safe la riatomizzano fondendo gli effetti su un generatore nuovo;
  (2) trasporto pigro. Ordine pratico: definizione formale del peso safe e del generatore fresh; test
  differenziale su dd2 I I; implementazione minima spenta per default; 2 2 2 I I e 2 2 2 2 I I; dd3 I I; solo
  dopo trasporto pigro e grafi ELL. Poi, in quest'ordine: varianti larghe di `expexp3bis` (64 e 256 copie
  esterne) e limite della latenza sulla catena di circa 65.590 livelli (valutazione ad albero per
  associatività?), scala dd7/dd8 con meno lavoro, condivisione degli sharing operator e dizionario per coppia di
  rank, infine fusione delle parole, allocatori e copie del backend (con il canale in memoria condivisa, sotto
  "Prestazioni e parallelismo").
- [x] Definizione formale (2027-01-01, `agents/safe-fresh.md`): corsa safe se $T=B$ (Proposizione 1: allora agisce
  come un generatore di lift $D+1$ su ogni lettera fuori dal suo livello; comprende SR1-SR3, esclude SR4);
  controllo sul peso ricomposto (due frammenti safe possono dare un tutto non safe e viceversa); regole esatte
  R1-R4 e Teorema 1 (stesso prodotto delle parole espanse); generatore chiuso per sempre (R4′, semantica di BOHM)
  esatto se e solo se non ci sono annichilazioni miste (Proposizione 2, dalla separazione dei nomi di Safe-PELCR).
- [x] Implementazione (2027-01-01, MEMORY): `PELCR_SAFE=1` (spento per default), `fused.c` e `h/fused.h`, lettera
  fusa di tipo 0 (libero) accanto a `L_RUN`; regole in `symbolic.c`; espansione all'invio e rifusione all'arrivo;
  limite di ADDREV contato sulle lettere espanse e, con `PELCR_SAFE=1`, oltre MAXLETTERS/2; `PELCR_SAFE_CHECK=1`
  controlla ogni prodotto con lettere fuse contro quello delle parole espanse; contatore delle annichilazioni
  miste.
- [x] Test differenziale (cloud, 2027-01-01, MEMORY): `make test-safe` (parole casuali con catene e corse fuse a
  confini casuali, tre impostazioni dei flag: 600.000 coppie, 0 differenze; due mutazioni delle regole trovate
  subito) e `scripts/prova-safe.sh` (dd2 I I, 2 2 2 I I, 2 2 2 2 I I, dd3 I I con budget: stessa forma normale
  nelle tre varianti, stessa esecuzione di ADDREV con e senza fusione, a limite 8 e 32).
- [x] Limiti di ADDREV più alti (cloud, MEMORY): 2 2 2 2 I I da 64.380 composizioni (limite 8) a 13.748 (32; senza
  fusione si ferma: peso oltre 64 lettere), 6.092 (128), 2.372 (512), 2.092 (1023), 1.756 (4096); BOHM 260.
- [x] `scripts/test_classes.sh` con `PELCR_SAFE=1 PELCR_SAFE_CHECK=1` (cloud, NP 1 2 4, stress a 4 e 8,
      `MPIRUNFLAGS=--oversubscribe`, 2027-01-01): 45 test, 0 FAIL. Senza `PELCR_SAFE` `scripts/prova-spec.sh` dà gli
      stessi numeri di prima (50 coppie uguali, passi come nel MEMORY del 2026-12-28).
- [ ] Sul Mac o su iulia: `scripts/prova-safe.sh` con limiti alti (`VARIANTS`, `COMPARE=none`) e dd3 I I più lungo
      (`FIRES_dd3II`); test_classes con `PELCR_SAFE=1` a più rank.
- [x] Annichilazioni miste classificate (cloud, 2027-01-01, copia con un log, MEMORY): dd2 I I 2, 2 2 2 2 I I 4-6,
      dd3 I I 12 con 200.000 fires (2 2 2 I I nessuna). Sono tutte dello stesso tipo: una corsa safe di due lettere
      (un fan di lift 2 o 3 e un suo ramo, per esempio w(4,2) !1 w(2,0)) contro una corsa più lunga che comincia
      con le stesse lettere allo stesso livello, cioè una copia che ADDREV ha allungato e `WeightConcat` ha rifuso
      in una voce nuova. Il prodotto classico annichila il prefisso e riesce; R4′ darebbe 0.
- [x] R3′ e corse safe atomiche (Marco, 2027-01-01 sera; cloud, MEMORY). R3′ (esatta): una lettera fusa contro una
      corsa che la ha come prefisso si annichila in un passo e lascia il suffisso; 90.796 prefissi nel test
      differenziale, 0 differenze; le annichilazioni miste vanno a 0 su dd2 I I, 2 2 2 2 I I e dd3 I I. Corse safe
      atomiche (`PELCR_SAFE=2`, `FuseWordKeep`; marcatori nei messaggi fra rank): anche così 0 annichilazioni miste,
      le copie si annichilano con R3 e le voci si dimezzano, ma i passi crescono (+21 % su 2 2 2 2 I I al limite 8,
      8 volte al limite 128). R4′ (`PELCR_SAFE_CLOSED=1`): stessa esecuzione della versione esatta ai limiti 8, 128 e
      1023, in entrambi i modi.
- [x] R4′ sugli altri esempi (cloud, MEMORY): con `test_classes.sh` R4′ sbagliava `dd2succ` (1 invece di 256) e un
      termine casuale del test del read-back (rand51), dove la versione esatta contava annichilazioni miste di un
      secondo tipo: la corsa fusa contro le stesse lettere non fuse. Aggiunta R3″ (esatta: prefisso comune fra una
      corsa fusa e lettere scritte per intero): miste a 0 e R4′ giusto anche lì.
- [x] Batterie complete con R3″ (cloud, 2027-01-01, una dopo l'altra): `test_classes.sh` con `PELCR_SAFE=1
      PELCR_SAFE_CLOSED=1` (la semantica di BOHM) 45 test, 0 FAIL; con `PELCR_SAFE=2 PELCR_SAFE_CHECK=1` 45 test, 0 FAIL.
      Attenzione: `make test-nd` ricompila sempre (`test-nd: gcombustion`), quindi due batterie in parallelo nello
      stesso albero si disturbano.
- [ ] Sul Mac e su godel: le stesse batterie e `prova-safe.sh` con i modi (`VARIANTS` con `PELCR_SAFE=2` e
      `PELCR_SAFE_CLOSED=1`); su iulia i tempi a più rank.
- [x] Cancellazione delle corse safe di lift 1 (Marco, 2027-01-01 sera; `PELCR_SAFE_ERASE`, cloud, MEMORY): con il
      solo criterio locale non è corretta. Su dd2 I I e 2 2 2 2 I I il controllo trova prodotti che danno 0 dove il
      classico riesce; su 2 2 2 I I il grafo finale non si legge e le composizioni salgono (430 → 498). Nella semantica
      chiusa quelle corse vengono interrogate al loro livello da lettere che non sono loro copie (contatore "of lift
      1": dd2 I I 11, 2 2 2 I I 8, 2 2 2 2 I I 24, dd2succ 9; rand51 e dd4 0). Proposizione 3 in `agents/safe-fresh.md`.
- [ ] Safeness di Asperti e Chroboczek durante la riduzione, prerequisito della cancellazione: una marca sulle lettere
      duplicate da una λ o da un'applicazione, portata nelle copie e nei residui (come `lineage.patch` di Safe-PELCR);
      cancellare solo le corse interamente safe in quel senso e controllare che il contatore "of lift 1" resti 0 su
      di esse. Da definire prima sulla carta: quali eventi della DVR corrispondono alla duplicazione da λ o
      applicazione (il paper lo lascia aperto, sezione "Safeness and speculative evaluation").
- [ ] R4′ sui termini con lettere esterne (oggi vale solo sulle parole senza).
- [x] Versione dei safe che funziona, fissata prima del trasporto pigro (Marco, 2027-01-01 sera): `PELCR_SAFE=1`, cioè
      corse massimali con le regole esatte R1, R3, R3′, R3″ e R4 (Teorema 1 di `agents/safe-fresh.md`: stessa
      esecuzione della macchina senza fusione con il limite di ADDREV di default). Verificata con `make test-safe`,
      `prova-safe.sh` e `test_classes.sh` con `PELCR_SAFE_CHECK=1` (cloud, 45 test, 0 FAIL; MEMORY). `PELCR_SAFE=2`, `PELCR_SAFE_CLOSED=1` e
      `PELCR_SAFE_ERASE` restano esperimenti. A più rank tenere `PELCR_REV_CAP` ≤ 32: un peso fuso parte espanso e oltre
      MAXLETTERS lettere il programma si ferma.
- [x] Prova generale di `PELCR_SAFE=1` su iulia (Marco, 2027-01-01 22:00, HEAD dc94a41,
      `OUTPUT/prova-generale-20270101-220004`, tabella in MEMORY): dd5, dd6, dd7 a 1, 16, 64 e 127 rank, 3 run, 72 run
      `ok` con le famiglie giuste. Neutro: tempo utile fra −3,5 % e +4,0 %, tutto dentro la dispersione tranne dd5 a 16
      rank (−3,5 % su mezzo secondo); a 1 rank stesse composizioni. Su dd-n non c'è quasi niente da fondere (cloud,
      dd5: pesi di al più 4 lettere, passi del prodotto −1,5 %).
- [x] Su godel `PELCR_SAFE=1 CLASSES="A B C" NPS="1 2 4 8 16" scripts/test_classes.sh` (2027-01-02,
      `OUTPUT/test-classes/godel-safe` su godel, MEMORY): 45 test, 1 FAIL, non dei safe. In A/stress dd2succ un run su
      120 (REV 0, NP 8, r6: `ok`, 18 famiglie, 6.605 composizioni) ha la riga `Result: (2) ...ending`: l'output del
      rank 0 spezzato fra i due spazi di `Result:  ` e una riga del rank 2 in mezzo. Corretto in `main.c` (patch 0034):
      la riga si stampa con una sola scrittura dopo aver svuotato stdout.
- [ ] Passaggio in `addrev-frontend` con `PELCR_SAFE=1` spento per default (deciso da Marco, 2027-01-02 15:23: è il
      riferimento; merge dal Mac). Regressione: `make test-safe` e `scripts/test_classes.sh`. Acceso non costa nulla
      su dd-n, e il guadagno viene sui pesi lunghi (2 2 2 2 I I, limiti alti), dove a più rank serve prima il
      dizionario per coppia di rank.
- [ ] Profondità della catena critica con i limiti alti (copia strumentata di `depth-lineage-instrumentation.diff`):
      a parità di limite non cambia, perché l'esecuzione è la stessa.
- [ ] Più rank con limiti alti: oggi un peso fuso parte espanso e oltre MAXLETTERS lettere il programma si ferma;
      serve il dizionario delle voci per coppia di rank (voce = (rank, indice)).
- [ ] Concatenazione senza espansione (`canon_word` lavora sulle parole espanse: oltre il limite 4096 il tempo per
      composizione cresce; senza limite non finisce).
- [ ] dd3 I I: l'esplosione non viene dalle catene unarie; servono le regole SR su configurazioni non unarie.
- [ ] Studio: fusione in avanti al passo t (l'unarietà è nota senza aspettare l'EOT) al posto del messaggio
      ADDREV all'indietro; meno dipendenza dall'ordine, forse senza hold.
- [ ] Condividere gli sharing operator (proposta di Claude, Marco 2026-12-30: aggiungere e misurare). Due varianti:
      (1) nella rappresentazione, ogni parola distinta una volta e l'arco con riferimento e traslazione (memoria e
      copie, non composizioni); (2) nella struttura, come BOHM: le parole di controllo tornano nodi su un filo,
      condivisi dai cammini che ci passano, e due operatori adiacenti si fondono subito in un generatore fresh
      (ibrido DVR più nodi di controllo, passo locale). Dentro DVR l'alternativa leggera sono le regole SR di Marco:
      un passo simile ad ADDREV che fa incontrare subito le copie destinate ad annichilarsi.
- [x] Misura (cloud, copia strumentata 08e989a + `OUTPUT/speculative-safe/depth-lineage-instrumentation.diff`,
      analisi in `OUTPUT/speculative-safe/twins/`, 2026-12-30, MEMORY): dd3 I I fra 150.000 e 1 M composizioni, 99,6 %
      trasporti. Condividere nel nodo non toglie quasi nulla (una parola passa per lo stesso nodo 1,01 volte con
      ADDREV). Le gemelle che si annullano nascono nello stesso nodo e si incontrano una o due mosse dopo, in un nodo
      già esistente: anticiparle vale circa l'1 %. Il 94 % delle copie discende da 10 parole nate nella fase β; si
      moltiplicano per circa 3 in nodi sempre nuovi, creati dai trasporti stessi.
- [x] Letture (cloud, 2026-12-30, MEMORY, `twins/reads.py`): dd3 I I fino a 1 M composizioni, il 99,3 % sono
      trasporti e lo 0,74 % legge davvero le parole (zero, annichilazioni, ottimizzazioni dell'uno, altro). Delle
      1,87 M copie dei 10 alberi più grandi ne viene letta almeno una volta lo 0,47 %. Le parole 2176 e 2178 sono
      quelle portate nei trasporti, le 8 parole di sole w quelle attraversate.
- [ ] Trasporto pigro: un incrocio che non crea un nodo (la parola alta passa accumulando la traslazione D e si
      compone solo quando qualcuno la legge), l'analogo dello scambio di posto di due operatori in BOHM. Le letture
      dicono che il margine è quasi tutto il lavoro di dd3 I I dopo la fase β. Da definire: come rinviare un incrocio
      senza cambiare quali parole si incontrano poi (gli incontri dipendono dai nodi che i trasporti creano), e da
      dimostrare. Dopo `PELCR_LAZY` (sotto) è la strada che resta: bisogna togliere i trasporti, non i loro messaggi;
      per esempio una traslazione pendente attaccata all'arco, calcolata solo in un incontro che legge le parole.
      Da provare presto con una corsa vera, non con una simulazione sul prefisso di E.
- [ ] Con meno lavoro la catena critica pesa di più: rifare la scala (dd7, dd8) alla fine.
- [ ] Trasporto pigro (linea 2 del piano del 2027-01-01; Marco: a un rank, senza MPI). Prima definizione in
      `agents/trasporto-pigro.md` (2027-01-01): in un trasporto fra nodi caldi il residuo che porta la parola alta resta
      parcheggiato nel nodo nuovo $m$ e parte solo al primo arrivo in $m$ dal lato dell'altro residuo; la Proposizione 4
      dice che i cammini regolari di bordo non cambiano (un residuo mai rilasciato sta solo su cammini che attraversano
      $m$, e nessuno lo attraversa). Obblighi aperti: EOT e hold (il lato che aspetta il residuo parcheggiato resta
      aperto, meno ADDREV), nodi freddi, ADDREV e l'ottimizzazione dell'uno come arrivi, memoria, il controllo delle
      famiglie in `test_classes.sh`.
- [x] Trasporto pigro, misure prima dell'implementazione, senza cambiare la semantica (piano di Marco del
      2027-01-02 15:23; `OUTPUT/trasporto-pigro/`, sezione 6 di `agents/trasporto-pigro.md`, MEMORY). Sulle
      esecuzioni complete (dd2 I I, dd3, dd2succ, dd4) ogni residuo parcheggiato viene rilasciato: nessun lavoro
      tolto, solo ritardi e ADDREV perse per i lati aperti (dd4: 734 su 2.793 con la metà alta, 168 con la bassa).
      Su dd3 I I, a finestre da 50.000 a 1 M composizioni, il calcolo sul prefisso di E dava a L dal 2 al 7 % del
      lavoro con la metà alta; corretto dall'implementazione (sotto): era una sottostima, L vero fa presto lavoro
      che E fa dopo e non si ferma.
- [x] `PELCR_LAZY` (Definizione 2) provato e lasciato fuori dai sorgenti (Marco, 2027-01-02 16:42: "quindi è
      abbastanza inutile"; 16:43 il codice come diff in `OUTPUT/trasporto-pigro/lazy-implementation.diff`, sopra la
      0035; sezione 7 di `agents/trasporto-pigro.md`, MEMORY). Corretto: forme normali e valori calcolati uguali.
      Inutile come accelerazione: il trasporto si fa lo stesso (si rinvia solo un messaggio) e il rilascio arriva
      quasi sempre, di solito da un altro trasporto. Sui termini completi più lavoro (dd4 52.987 → 67.663); su
      dd3 I I nessuno scartato, memoria circa doppia. Niente prova su godel.
- [ ] Dopo: la comunicazione (meno copie e allocazioni, dizionario condiviso delle parole, forse memoria condivisa
      fra rank).

### Termini di ELL e LLL (dal 2026-12-30)

Sulle reti di ELL i safe non hanno effetto (PPDP 2000): sono il banco di prova del parallelismo senza
bookkeeping. EXP3 del TOCL = `expexp3bis` (Marco).

- [x] Grafi di `PROGRAMS/COMBUSTION/INPUTS` (2001-2004) in `pelcrexamples/inputs/`, ognuno con un `.plcr` di due
      righe (`#gml "inputs/x.gml"`); `scripts/prova-inputs.sh`; README con origine, formato, codifica (Pedicini,
      *Remarks on Elementary Linear Logic*, ENTCS 3, 1996) e misure (cloud, MEMORY 2026-12-30).
- [x] expexp3bis nel cloud: 1,40 M composizioni, ADDREV −0,02 %, catena critica 65.590 livelli (quasi 2^16),
      parallelismo medio 29.
- [ ] Sul Mac o su iulia i grafi che superano i 30 s e i 7 GB del cloud: `GRAPHS="exp4 exp5 expexp expexp2 f5
      dd4IIp dd5IIp" LIMIT=3600 scripts/prova-inputs.sh`, poi expexp3bis a più rank (speedup del TOCL: circa 12
      su 32 processori, limitato da una fase finale sequenziale).
- [ ] La catena di 2^16 livelli di expexp3bis: intrinseca al termine o dovuta alla codifica dell'iterazione (la
      composizione di 2^16 funzioni è associativa e si potrebbe fare ad albero)?
- [ ] dd4II e dd5II con e senza `+`: quale delle due versioni collega male le I.
- [ ] Parser per i λ-termini tipabili in EAL, non per i grafi (Marco, 2026-12-30): inferenza del tipaggio come
      nei lavori di Baillot (Baillot–Coppola–Dal Lago, light logics e riduzione ottimale; inferenza di tipo per
      EAL di Coppola–Martini) e costruzione della rete stratificata, con le scatole date dal tipaggio, al posto
      della traduzione standard. Oggi un termine di ELL entra solo come grafo GML. In futuro anche i termini
      tipabili in light linear logic, come DLAL di Baillot (Baillot–Terui; inferenza di tipo di
      Atassi–Baillot–Terui). Da riprendere: la "boxmode" della versione del 2006 (`pelcr_SP`, `buildgraph.c`:
      `BuildLambdaInBoxMode`, `BuildLiftInBoxMode`, `BuildUnliftInBoxMode`), λ-termini con le scatole esplicite.

### Accumulo degli unari: ADDREV (`PELCR_REV=1`)

Stato: committato in 083b586 (2026-11-26), sopra EOTADD (329904f), dentro `addrev-frontend`. Meccanismo di
Marco: una catena di archi unari diventa un solo arco. Per ora niente safe operators, solo l'accumulo degli unari.

- [x] Un rank: read-back 88/88, 582 termini casuali, 17/17 nf e Obs = EX
- [x] Limite all'accumulo: `PELCR_REV_CAP` (REVLETTERS = 8), MAXLETTERS = 64
- [x] dd4 da 3,86 M a 0,93 M composizioni; dd5 completo sul Mac (211 s, 252,7 M composizioni, 16,9 GB)
- [x] dd6 completo su iulia (2026-12-07, vedi sotto)
- [x] Più rank: crash in `RevArrive` corretto da `addrev-order.patch` (5a1a54f, 2026-12-19).
      Campo `revkeep` in `struct edge`: l'arco che aspetta un ADDREV non viene spostato dall'ottimizzazione
      dell'uno. Stress dd2succ a 4 e 8 rank con PELCR_REV=1: 0882246 9 crash su 60 run, la patch 0
      (`OUTPUT/addrev-order-2026-12-19/risultati.txt`). Va spuntata anche la voce in Safe-PELCR (Marco)
- [ ] Più rank: lavoro e grafo finale cambiano con NP e da una run all'altra (dd4 a 2 rank fra 173.000 e 482.000
      composizioni): uno speedup va riportato con le composizioni
- [ ] A un rank PELCR_REV=1 fa circa tre volte le composizioni di 2–8 rank (dd4: 934.344 contro 300.000–370.000,
      anche in 0882246): capire da dove viene la differenza. 2026-12-27: in gran parte dagli unari il cui EOT
      arriva da solo, dopo l'arco (`rev_missed`); con `PELCR_HOLD=1` dd4 a 1 rank 52.987, a 2-4 rank 52,7-55,0 k
- [ ] Con ADDREV il lavoro di dd5 e dd6 su più rank cambia fino a un fattore 2: dd5 ha un pavimento netto a
      44,9 M composizioni (raggiunto spesso, mai superato in basso) e arriva a circa 90 M (spesso 88,8–90,9),
      con valori intermedi; dd6 12,0·10⁹ (755,3 s a 256 thread, 2026-12-20 05:28) o 24–25,5·10⁹, stesse
      famiglie; su dd3 e dd4 la variazione è continua. Indizio (cloud, contatori dell'altro agente): dd4 a 1 rank
      61.821 composizioni ADDREV e 934.344 in tutto, a 2 rank 5.724 e circa 300.000: conta quali contrazioni
      avvengono, non quante. Il pavimento di dd5 è molto preciso: 44,88–44,99 M su iulia e sul Mac, con entrambe
      le posizioni dei nodi, a 8, 16, 64 e 128 rank; sul Mac a 8 rank 15,6–19,0 s contro 31–39 s sul livello alto
      (`OUTPUT/aggregazione-2026-12-19/iulia-20261220-0528-dd6-256-meta-lavoro.txt`). Trovato (2026-12-20, cloud,
      `OUTPUT/addrev-livelli/risultati.txt`): decide l'orientamento dei nodi nuovi. L'arco verso la sorgente
      dell'ultimo arrivato (XJ) esce a sinistra, e ADDREV contrae solo gli archi unari che escono a sinistra;
      il prodotto è simmetrico, quindi i lati si possono scambiare senza cambiare la riduzione. A 1 rank l'ordine
      FIFO orienta sempre male: con ogni nodo rovesciato (`PELCR_MIRROR=1`, `scripts/patches/orientamento.patch`)
      dd5 a 1 rank passa da 252,7 M a 45,06 M composizioni, dd4 da 934.344 a 284.056. Read-back verificato
      (forme normali uguali a REV=0, test-nd 68/68). Sul Mac il pavimento è uscito anche a 16 e 32 rank
      (place 16: 44,88 M in 5,7 s; old 32: 44,90 M in 9,5 s)
- [ ] Orientamento dei nodi nuovi su più rank: provare sul Mac e su iulia `VARIANTS="place mirror3"`
      (`scripts/aggregazione.sh`, dd5, REV=1; e `NPS=1` con `mirror1`). Il modo 3 non dipende dall'ordine di
      arrivo; nel cloud tiene il pavimento a 1 e 2 rank su dd5, ma su dd3 e dd4 il lavoro varia ancora (altre
      dipendenze dall'ordine: l'EOT che viaggia con l'arco unario, l'inoltro di ADDREV a lato chiuso). Se regge,
      decidere con Marco se metterlo nei sorgenti (default); a 1 rank già ora `MIRROR=1` o `3` vale 5,6 volte.
      **Nei sorgenti come default dal 2026-12-20** (9141443, richiesta di Marco): `PELCR_MIRROR=3` senza
      variabili, `PELCR_MIRROR=0` per l'orientamento di prima; test-nd 98/98 a 1 rank (REV 1 e 0) e con un
      backend di 4 rank. Le misure su più rank restano da fare con il nuovo default
      Mac, 3 serie (2026-12-20 07:15–07:28), dd5 REV=1: a 1 rank `mirror1` 24,3–26,7 s, 45,06 M, picco 3,6 GB
      (place 144,7–160,7 s, 252,7 M, 10,7 GB). A 8 rank `mirror3` sempre sul pavimento (45,29 / 45,14 / 44,95 M),
      place 44,89 / 67,6 / 56,35 M: i livelli intermedi spariscono. A 16 rank resta il raddoppio, `mirror3`
      89,30 / 44,93 / 89,63 M, place 88,79 / 47,2 / 44,88 M: il livello alto ha esattamente il doppio di archi
      freddi (39,3 M contro 19,76 M), un evento binario diverso dall'orientamento
- [ ] Seconda scelta che dipende dall'ordine: l'ottimizzazione dell'uno quando entrambi i residui sono uno
      (pesi uguali) toglie XI; togliere XJ (`PELCR_ONEPREF=1`) a 1 rank porta dd4 a 281.488 senza rovesciare i
      nodi. `canon` = `PELCR_MIRROR=3 PELCR_ONEPREF=2` (entrambe le scelte fissate dai lati del nodo del fire):
      dd3 4770, dd4 286.517 a 1 rank; nel cloud su più rank dd3 4424–5942, dd4 279–299 k (anche a 8 e 16 rank;
      una run a 357 k). Read-back con `canon` verificato (test-nd 68/68, forme normali, stress 20/20). Da provare
      sul Mac a 16 rank: `VARIANTS="mirror3 canon"`, più serie, per vedere se il raddoppio sparisce
      Mac 07:32–07:33, 16 rank: mirror3 44,99 / 44,95 / 44,99 / 90,49 M, canon 44,95 / 44,94 / 88,84 / 44,94 M:
      pari, il raddoppio non dipende da queste due scelte (su dd2 e dd3 nel cloud non compare)
      iulia, dd6 a 256 thread con `mirror3` (c5d454f, vader come la run da 755 s): 832,1 s, 11.999.543.724
      composizioni, 226 famiglie, max/mean 1,32: sul pavimento, come la run migliore di place (755,3 s,
      11.995.149.791; il 10 % di tempo in più è la velocità per composizione, 14,4 contro 15,9 M/s). Una run sola:
      per la frequenza del pavimento servono più run di dd5 su iulia (place e mirror3 a 64/128/256)
- [ ] ADDREV da qualunque lato, deciso dalla sorgente (`PELCR_REV_ANYSIDE=1`, `scripts/patches/addrev-lato.patch`
      su 56aa55f, non nei sorgenti; idea di Marco, 2026-12-20): l'arco unario chiede l'ADDREV qualunque sia il
      lato da cui esce, e il nodo n lo tiene senza bruciarlo finché la sorgente v risponde (i messaggi per n
      aspettano con lui, poi passano in testa alla coda nel loro ordine). v accetta se non tiene un ADDREV
      sull'altro lato, non è freddo e non aspetta a sua volta (niente cicli di attesa); se rifiuta, n brucia
      l'arco con il suo peso. L'inoltro lungo le catene è spento in questa modalità (a 1 rank non capitava mai).
      Cloud: a 1 rank dd2 473, dd3 4624, dd4 277.096, dd5 44.920.995 (normale 553 / 9213 / 934.344 / 252,7 M,
      mirror3 490 / 4994 / 291.554 / 45,24 M), identici con `PELCR_MIRROR` 0 o 3: l'orientamento non conta
      più; 0 rifiuti. Su 2–8 rank dd3 4399–5024, dd4 277–301 k, dd5 a 2 rank 44.910.750; rifiuti 1–56.
      Forme normali uguali a REV=0, test-nd 68/68 a np 1, 2, 4, costanti ok (tranne crypto), stress dd2succ
      20/20 a np 4 e 8. Da provare sul Mac a 16 rank e su iulia (`VARIANTS="default anyside"`); poi decidere
      con Marco se metterlo nei sorgenti e se riattivare l'inoltro con la stessa domanda alla sorgente.
      Resta da vedere la convenienza (idea di Marco): se un nodo ha due archi unari, quale lato contrarre
      (per esempio quello con più controarchi); oggi vince il primo che arriva, ma i rifiuti sono rari
      Mac, 16 rank, 6 serie (2026-12-20 23:49–23:51, d698344): default (modo 3) 88,87 / 44,96 / 46,42 / 45,32 /
      45,17 / 44,95 M, anyside 44,90 / 88,78 / 44,88 / 44,90 / 80,17 / 88,84 M. Il raddoppio resta anche con il
      lato qualunque: non dipende dal lato degli ADDREV. Prossimo passo: grafi finali di una run a 45 M e di una
      a 89 M (`COLDFILES=1`), statistiche con `OUTPUT/addrev-livelli/coldstat.c` (componenti dal nodo P, gradi,
      lunghezze e pesi più frequenti).
      Fatto (2026-12-20 23:54, d698344, default, 16 rank): 44.949.452 composizioni → 19.763.675 archi freddi,
      88.886.244 → 39.277.822. Una sola componente in entrambi (dd5 non ha fan 0-ari). Nucleo identico (31.249 lati
      con 5 archi, 7 con 2, stessi pesi più frequenti); raddoppiano i lati unari (19,6 M → 39,1 M). Lunghezze
      (lettere p, q, w): nella run bassa 19,48 M archi da 25 lettere, nella alta 19,52 M da 9 e 19,48 M da 16:
      ogni catena ha un anello in più non contratto, 9 + 16 = 25. "ADDREV not done (weight longer than 8
      letters)" passa da 12,1 M a 24,2 M. Ipotesi: il limite PELCR_REV_CAP=8 su B; il pezzo da 9 lettere si
      contrae solo se ADDREV arriva quando è ancora corto. Cloud, 1 rank: PELCR_REV_CAP=16 dd4 234.002 (8: 291.554;
      20 e 24 circa uguali a 16; 32 si ferma con weight too long), dd5 45,19 M. Da provare sul Mac a 16 rank:
      `VARIANTS="default cap16"`, più serie.
      Mac, 4 serie (2026-12-21 00:00–00:02): default 47,45 / 48,57 / 44,96 / 45,04 M (nessun raddoppio questa
      volta), cap16 44,89 / 44,99 / 44,93 M e una run fermata dopo 1,2 s con "weight too long in WeightConcat:
      more than 64 letters" su 5 rank: con MAXLETTERS=64 il limite 16 non è sicuro (A non ha limite). Cloud con
      `make MAXLETTERS=128`: dd4 a 1 rank cap 8/16/32/64 291.554 / 234.002 / 233.186 / 232.694, a 4 rank cap16
      183.604 e cap32 fermato (oltre 128 lettere). Da provare: `MAXLETTERS=128 VARIANTS="default cap16"`
      (lo script passa MAXLETTERS a make dall'ambiente), più serie, per vedere se il raddoppio sparisce.
      Mac, MAXLETTERS=128, 16 rank, 3 serie (2026-12-21 00:06): default 44,96 / 44,95 / 46,61 M, cap16 36,23 (4,5 s)
      / 44,89 / 46,68 M. Nessun raddoppio del default, ma un livello nuovo sotto il "pavimento": 36,2 M. Cloud,
      1 rank, MAXLETTERS=128, PELCR_REV_CAP=32: dd5 36.208.752 composizioni (deterministico), 15,0 M archi freddi
      (contro 19,76 M), peso più lungo 100 lettere, 58 s contro 75 s; cap 64 si ferma oltre 128 lettere. Il
      pavimento di 44,9 M era quello del limite 8: i livelli li decide quali anelli unari si contraggono, e il
      limite su B è una scelta che dipende dall'ordine. Il vero limite è la crescita dei pesi (accumulo degli
      unari): con pesi corti il limite si potrebbe togliere.
      Mac, MAXLETTERS=128, 16 rank, altre 8 serie (00:12): default 44,99 / 44,95 / 44,95 / 88,85 / 49,26 / 44,95 /
      45,10 / 90,07 M, cap16 44,96 / 44,99 / 48,01 / 45,36 / 45,13 / 37,12 / 36,32 / 44,89 M. In tutto con 128
      lettere: default raddoppia 2 volte su 11, cap16 mai su 11 (e 3 volte scende a 36–37 M): conferma che il
      raddoppio viene dal limite 8 su B.
- [ ] I pesi lunghi sono potenze di un solo unario sollevato. dd4 a 1 rank, MAXLETTERS=128, PELCR_REV_CAP=32
      (233.186 composizioni): tutti gli archi finali con 20 lettere o più hanno la forma !a w(6,4) (!3 w(6,4))^k
      (a da 5 a 16, fino a 80 lettere): lo stesso w(6,4) a livelli che crescono di 3, e 3 è proprio lo
      scostamento di w(6,4) (l - 1). Se nell'algebra una catena di questi si può fondere in un solo operatore
      (scostamento 3k), i pesi restano corti, il limite su B si toglie e il lavoro scende in modo stabile al
      livello basso (dd5 36,2 M a 1 rank con limite 32). È la regola "safe" sugli unari: da decidere con Marco.
      Misura (cloud, 2026-12-21, prodotto strumentato): le catene entrano poco nei prodotti. dd4 a 1 rank: 9.072
      passi dentro catene su 644.173 (1,4 %), catene di 2–7 copie, mai una testa che cancella o annichila; con
      limite 32: 6.932 su 506.653. Le catene lunghe stanno sugli archi che vanno nel grafo finale e non vengono
      più moltiplicati: la lettera aggregata non accelera il prodotto, servirebbe solo per la lunghezza.
      Più semplice: alzare MAXLETTERS (gli archi allocano già solo le loro lettere) e il limite su B.
      dd5 a 1 rank, limite 8 / 32 / 64 / 128 (MAXLETTERS 128, 128, 256, 256): 45,24 / 36,21 / 36,11 / 36,03 M,
      peso più lungo 33 / 100 / 161 / 233 lettere, 71–78 s. dd4 con MAXLETTERS=256: limite 32 a 2 / 4 / 4 / 8
      rank 147.625 / 166.262 / 181.039 / 186.181, limite 64 154–192 k (limite 8: 277–344 k), 72 famiglie, nessun
      arresto. Read-back con limite 32: test-nd 68/68 e forme normali uguali a REV=0 a 1 e 4 rank.
      Da provare sul Mac: `MAXLETTERS=256 VARIANTS="default cap32"` a 16 rank, più serie; poi dd6 su iulia.
      Mac, MAXLETTERS=256, 16 rank, 3 serie (2026-12-21 00:47, 15c1b22): default 46,00 / 44,97 / 44,94 M in 5,6 s,
      cap32 18,96 / 15,89 / 19,94 M in 3,4 s (134 famiglie, 4,7–5,9 M composizioni/s contro 8,0), picco 3,5 GB
      contro 4,7. Peso più lungo 155–160 lettere; ADDREV inviati 87–265 mila, "not done (too long)" 3,1–4,0 M.
      Su più rank cap32 scende sotto il valore a 1 rank (36,2 M). Prossimo: dd6 su iulia con MAXLETTERS=512
      (margine per pesi più lunghi; nel cloud dd4 con 512 dà gli stessi risultati) e cap32.
      iulia, dd6 a 256 thread, MAXLETTERS=512, cap32 (2026-12-21 00:50): 626,7 s, 9.999.836.059 composizioni,
      226 famiglie, picco 2651 GB, 15,96 M/s, max/mean 1,17 (la migliore con limite 8: 755,3 s, 11,995·10⁹,
      3290 GB). Guadagno del 17 % sul lavoro, meno che su dd5 (2,3–2,8 volte): su dd6 i pezzi da contrarre
      sono probabilmente più lunghi di 32 lettere. Da provare cap64 e cap128 (con 512 il limite arriva a 256).
      Seconda run cap32 (01:01): 828,7 s, 11.993.528.833 composizioni, 3243 GB, max/mean 1,40: il livello di
      prima. Con cap32 dd6 cade su 10,0 o 12,0·10⁹ (una run ciascuno).
      **cap64 (01:41): 230,4 s, 4.416.937.348 composizioni, 226 famiglie, picco 1640 GB, 19,17 M/s, max/mean
      1,15**: 3,3 volte più veloce della run migliore con limite 8 (755,3 s), 2,7 volte meno lavoro, metà della
      memoria. cap128 si è fermato dopo 3,9 s (exit 255, da vedere nel log: probabilmente weight too long oltre
      512 lettere). Seconda run cap64 (02:19): 227,2 s, 4.136.740.879 composizioni, 1705 GB, max/mean 1,18; cap128
      di nuovo fermato dopo 4,9 s. Altre tre run cap64 (02:36): 245,3 / 233,2 / 242,5 s, 4,99 / 4,58 / 4,83·10⁹.
      In tutto cinque run cap64: 227–245 s, 4,1–5,0·10⁹, nessun raddoppio. Cloud, MAXLETTERS=512 e cap 64:
      test-nd 68/68, forme normali uguali a REV=0 a 1 e 4 rank. Da decidere con Marco: MAXLETTERS=512 e
      PELCR_REV_CAP=64 come valori normali nei sorgenti.
      cap128 con MAXLETTERS=1024 (02:37): 190,5 s, 2.078.345.432 composizioni, 1345 GB, 10,91 M/s, max/mean 1,34
      (una run). Il lavoro dimezza ancora ma ogni composizione costa quasi il doppio (pesi lunghi: record dei
      messaggi e buffer crescono con MAXLETTERS). Qui la lettera aggregata (catena di unari in una lettera)
      servirebbe per la lunghezza dei pesi, non per i passi del prodotto
- [x] Catene di unari come una lettera sola (strada 2, 2026-12-21; **nei sorgenti dal 21 dicembre sera**, attive
      per default, `PELCR_RUNS=0` le spegne, `PELCR_RUN_CAP_EXPANDED=1` misura il limite su B sulla parola scritta
      per intero: la riduzione di prima, per controllo; `scripts/patches/catene-unari.patch` resta per le HEAD
      precedenti; `OUTPUT/addrev-livelli/risultati-catene.txt`). Una catena w(i,l) a m, m+s, ...
      (s = l-1, almeno 3 copie) è la lettera a m più una coda (L_RUN) all'indice dell'ultima copia; nel prodotto
      un solo token: "!n" la passa in un passo, il resto ne scioglie la prima copia. Il prodotto è esatto: con il
      limite misurato sulla parola intera la riduzione è identica a quella senza catene (dd2-dd4, limite 8 e
      32). Con le catene il peso più lungo è di 4 lettere e il limite su B non scatta più: a 1 rank dd5
      36.031.372 composizioni in 31 s (prima 45,24 M in 75 s), dd4 232.622; dd4 su 2-8 rank 161-199 k, dd5 a 2
      rank 9,52 M in 12 s. Read-back: test-nd 68/68, forme normali, costanti, stress. Da provare: Mac a 16 rank
      e iulia dd6 (`VARIANTS="nocatene catene"`, MAXLETTERS normale).
      iulia (2026-12-21 08:38, 5cd8121 + patch): **dd6 a 256 thread 88,2 s, 240.605.546 composizioni, 47,7 GB**,
      226 famiglie, max/mean 2,60; a 64 rank 123,1 s, 144.857.190, 14,7 GB, max/mean 1,10. Rispetto a cap128
      (190,5 s, 2,08·10⁹, 1345 GB) 8,6 volte meno lavoro e 28 volte meno memoria; rispetto al 7 dicembre
      (5529,5 s, 25,5·10⁹) 100 volte meno lavoro. Con così poco lavoro conta il resto (avvio dei rank,
      sbilanciamento a 256): da misurare a 1, 8, 16 rank per il riferimento sequenziale e il numero di rank
      migliore. A 32 rank (08:42): 256,3 s, 692.089.792 composizioni, 43,9 GB: il lavoro varia molto con NP
      (145–692 M). Giro completo dei test: `scripts/prova-catene.sh` (copia di HEAD con la patch, classi A, B, C
      con e senza catene e confronto, poi C su dd5 e dd6).
      A 1, 8, 16 rank (08:47): 1 rank fermato al limite di 4 ore dopo 10,22·10⁹ composizioni (0,71 M/s, 362 GB,
      20,9 M nodi vivi); 8 rank 476,0 s e 16 rank 362,4 s, entrambi 789,5 M. Con le catene un rank solo fa molto più
      lavoro che più rank (anche dd5 nel cloud: 36,0 M a 1 rank contro 9,5 M a 2), e l'orientamento non c'entra
      (dd5 a 1 rank 35,4–36,2 M con mirror 1, 3, lato qualunque, ONEPREF=2; mirror 0 e ONEPREF=1 escono dalla
      memoria del cloud). Da capire con dd4 (1 rank 232.622, 2 rank 160.920–175.805) e il visore.
      Grafo finale di dd5 (cloud, 2026-12-22, 84eb63a, coldstat): 1 rank 36,03 M composizioni e 14,25 M archi freddi,
      2 rank 11,34 M e 3,89 M. In entrambi è un albero di catene unarie (14,09 M contro 3,73 M lati con un solo
      arco entrante, 31.249 lati con cinque, una componente); a 1 rank 9,65 M archi hanno un peso di 25 lettere
      scritte per intero e 3,38 M di 50, a 2 rank 2,53 M archi hanno la catena intera di 79 lettere. Il lavoro
      segue il numero di pezzi in cui restano spezzate le catene unarie nel grafo finale (composizioni circa 2,5–3
      volte gli archi freddi). Prossimo passo: per ogni punto di spezzatura, perché l'ADDREV non c'è stato (nodo
      freddo, ADDREV già sull'altro lato, lato destro, attesa) con un contatore per motivo, a 1 rank su dd4 e dd5.
      Giro su iulia con le catene nei sorgenti (2026-12-21 19:22, 84eb63a, `OUTPUT/prova-catene/iulia-20261221-192219`):
      dd6 C-local 64 rank 259,4 M in 34,8 s, 128 rank 306,7 M in 36,1 s, 256 thread 311,8 M in 98,2 s; dd5 C-local
      4,98–7,62 M, C-front 3,80–9,45 M a 16–128 rank; dd4 con ADDREV catene/senza 0,38–0,81. Stessi ordini di
      grandezza della patch (13:58): la variazione è da run a run. Il codice delle catene nei sorgenti è quello
      della patch (symbolic.c identico; in rev.c lo stesso test, in `rev_length`).
      Giro completo su iulia (`scripts/prova-catene.sh`, 13:58, 78acac5): dd5 con le catene in classe C 3,3–8,7 M
      composizioni a 16–128 rank in 2–5 s; **dd6 C-local 333 M in 39,4 s a 64 rank, 253 M in 40,8 s a 128, 506 M in
      89,0 s a 256**, 0 FAIL. dd4: rev 0 identico con e senza catene, rev 1 tra 0,44 e 0,80 del lavoro.
      Riassunti completi: 45 test e 1 FAIL in entrambe le serie, lo stesso (A/stress dd2succ, righe Result
      spezzate su molti rank: c'era già senza catene); `confronto.txt` tutto uguale (forme normali, costanti,
      famiglie di B e C), tranne le famiglie di A/nf k2i (4 e 3 contro 4) con la stessa forma normale
      (`OUTPUT/addrev-livelli/iulia-20261221-1358-prova-catene.txt`). Da guardare a parte: lo stress di dd2succ
      da 16 a 128 rank.
      Nei sorgenti (2026-12-21 sera, su 4847d24, consenso di Marco): h/weight.h, weight.c, symbolic.c, rev.c,
      combustion.c come la patch (in rev.c il limite è `rev_length()`), più i pesi lunghi scritti per intero.
      Una catena scritta per intero può superare MAXLENWEIGHT (32·MAXLETTERS+16 caratteri): dd5 a 1 rank ha 760
      archi freddi con peso di 286 lettere, 2289 caratteri, che venivano troncati a 2063 senza errore nel JSON del
      read-back, nei file del cold sink e nel GML. Ora `WeightStringSize`, `WeightBuffer`, `WeightToStringBuf`
      (weight.c) danno un buffer grande quanto serve in read_back.c, coldsink.c e print.c; WeightComponents tiene
      la coda della catena in u0. Verificato nel cloud sull'albero identico a quello del Mac: dd2-dd4 a 1, 2, 4
      rank come prima (dd4 1 rank 232.622; `PELCR_RUNS=0` e `PELCR_RUN_CAP_EXPANDED=1` 291.554), A-front
      test-nd 68/68 e nf uguali al riferimento a 1 e 2 rank, `make test-lean` 19 uguali su 19, `make visore`
      (con e senza il lavoro dell'altro agente in HEAD), dd5 cold sink su file: 2289 caratteri interi.
      Il visore (visore.patch) scrive i pesi in `char ws[MAXLENWEIGHT]`: per termini con catene lunghe
      conviene `WeightToStringBuf` anche lì.
      Frontend-backend nel cloud (2026-12-21 sera, 29f0f67 più il lavoro non committato dell'altro agente: h/var.h,
      main.c, io.c, channel.c, scripts/test_classes.sh con un backend nuovo per ogni run del frontend): NP 1 2 4,
      PELCR_REV 0 e 1. A-front test-nd 68/68 e nf tutti ok; A-const e A-stress (dd2succ a 4 e 8 rank, 10
      ripetizioni) 33 test, 0 FAIL; B dd3 34 e dd4 72 famiglie, C-front dd4 72, uguali con `PELCR_RUNS=0`
      (rev 0: rapporto 1,000). dd5 in B a 2 rank: la riduzione 27,9 s, poi il frontend scrive il grafo finale
      (2.814.333 archi, JSON 4,5 GB) con 605.110 pesi di almeno 2063 caratteri, il più lungo 11.083, tutti interi
      (senza la correzione dei buffer sarebbero stati troncati); nel cloud la scrittura del GML supera il limite di
      500 s. `scripts/prova-catene.sh` ha due parti nuove per iulia: dd5front (B su dd5, poi il peso più lungo del
      JSON) e dd6front (C-front su dd6). Nel lavoro dell'altro agente, in B le colonne ADDREV e one-opt del
      summary restano 0: `stats` legge `$n.out`, mentre i contatori sono in `$n.log`
- [ ] A/stress dd2succ fallisce da 16 a 128 rank anche senza catene (prova-catene, 2026-12-21): righe Result
      spezzate o diverse da 256; capire se è solo l'output interfogliato dei rank o un risultato sbagliato. Causa
      trovata il 2027-01-02 (godel, `godel-safe`): il rank 0 stampava la riga in tre pezzi e mpirun inoltra l'output
      di ogni rank a pezzi, tagliati dove il buffer di stdio è pieno. Dalla patch 0034 la riga parte con una sola
      scrittura; da rifare lo stress da 16 a 128 rank su iulia
      Giro completo su iulia (2026-12-21 13:58–15:34, `scripts/prova-catene.sh` su 78acac5 + patch, MPIRUNFLAGS
      `--use-hwthread-cpus --map-by hwthread --bind-to hwthread`, segment 512 MB, free_list_max 65536; esito
      incollato da Marco, `OUTPUT/prova-catene/iulia-20261221-135820` su iulia): dd5 "2 tests, 0 FAIL", dd6 "1 tests,
      0 FAIL". dd4 con PELCR_REV=0: con e senza catene lo stesso lavoro (rapporto 1,000; a più rank varia di qualche
      centinaio di composizioni su 3,86 M anche senza ADDREV). dd4 con PELCR_REV=1, catene / senza: 1 rank 232.622 /
      291.554 (0,80), 2 rank 0,80, 4 e 8 rank 0,70, 16–128 rank 0,44–0,58 (135.592–174.722 contro 302–317 k).
      dd5 con le catene: 3,26–8,68 M composizioni a 16–128 rank, 2–5 s (prima il pavimento era 44,9 M); archi freddi
      del grafo finale 0,90–2,80 M (prima 19,76 M o 39,3 M), circa un terzo delle composizioni: il lavoro segue
      ancora la dimensione del grafo finale, che varia con NP. **dd6 con le catene: 64 rank 333,0 M in 39,4 s,
      128 rank 252,7 M in 40,8 s, 256 thread 506,5 M in 89,0 s** (prima del 20 dicembre 1601,7 s; 7 dicembre
      5529,5 s). Composizioni al secondo 8,45 M a 64 rank, 6,20 M a 128, 5,69 M a 256, contro 1,18 M della run
      a 64 rank delle 08:38 (altri flag): con `--map-by hwthread` 64 rank stanno su 32 core di un socket. Da fare:
      ripetere dd6 a 64 rank con i flag di prima per separare l'effetto dei flag da quello del lavoro
- [x] Visore della riduzione passo passo (chat "visore-comparatore", 2026-12-20): due run di dd2 a 1 rank,
      normale e `PELCR_MIRROR=3` (553 e 490 composizioni, uguali fino al passo 50, prima differenza al 51),
      layout fisso per i nodi che non cambiano, nessuna sovrapposizione. `OUTPUT/addrev-livelli/visore/`:
      `dd2-visore.html` (si apre nel browser), modello `viewer.html`, `build_viewer.py`, `LEGGIMI.md`. I dati
      si rifanno con `PELCR_STEPDUMP=<file> make run FILE=dd2.plcr` (con `visore.patch`). Nel repo dal
      2026-12-20: `agents/visore/` (LEGGIMI, `visore.patch` rifatta su 9141443, `build_viewer.py`, modelli, dump
      e pagina di dd2; A ora va lanciata con `PELCR_MIRROR=0`)
      Layout a strati (2026-12-20, predefinito): sorgenti sopra, bersagli sotto, livello = 1 + massimo dei
      bersagli, nuova generazione che sale, grafo freddo a sinistra con archi blu; il layout libero resta nel menu
      Canvas (2026-12-20): zoom che tiene fissa la dimensione dei nodi, risalto del passo, dati per differenze;
      `dd3-m3-visore.html` (dd3 modo 3, 8.253 passi, 98 livelli). Da fare se serve: dd3 normale come seconda run
- [ ] Visore: guardare dove A e B si separano (passo 51: n13 fa due fire, n47 e n48 rovesciati in B; passo 148:
      primo ADDREV in B, nello stesso passo A fa due fire; in A il primo ADDREV è al 317) e quali catene unarie restano congelate in A
- [x] Separare i contatori del lavoro: `edge_compositions` resta il conteggio ordinario compatibile,
      `addrev_compositions` conta le concatenazioni ADDREV e `one_optimizations` era già disponibile. I contatori
      sono azzerati per termine, riportati nei log/stats e aggregati anche dal backend persistente; l'implementazione
      non introduce safe-operator.
- [ ] dd-n I I come banco di prova: BOHM lo riduce con poche interazioni, PELCR supera 5 GB già a dd3 I I
- Riferimento, non da implementare per ora: bozza dei safe operators speculativi su DVR (`Ped000628.tex`,
  copia in `agents/paper/`; paper: vedi la sezione "Paper sui safe operators in DVR")
- [x] ADDREV senza limite (= composizioni di ADDREV con l'aggregazione speculativa delle catene di w), 2026-12-14:
      quasi le stesse composizioni del limite 8 (dd4 −0,7 %, dd2 I I −19 %, dd3 I I uguale e sempre oltre 5 GB);
      risultati in `OUTPUT/addrev-nocap-2026-12-14/` e `claude/PELCR-safe-operators-bozza.md`
- [x] Test delle regole della bozza (copia nel cloud, 2026-12-14; patch e risultati in
      `OUTPUT/safe-rules-2026-12-14/`): senza tag risultati sbagliati (dd2 su succ/0 dà 2), con il tag tradotto in
      DVR (due varianti) corrette ma 0 cancellazioni; senza ADDREV ogni peso ha al più una lettera w
- [x] SR solo dove ADDREV fa incontrare i pesi (idea di Marco, 2026-12-14): sbagliato anche così (dd2 su succ/0
      dà 2); la lettera di sotto di ogni sequenza cancellabile viene sempre annichilata più avanti dal suo duale
      (dd2 I I: 53 sequenze, 255 incontri), quindi non è safe e un aggregato speculativo si scioglierebbe sempre
- [ ] Trovare le lettere mai annichilate ("chiuse per sempre", per esempio nei pesi del grafo finale) e vedere
      se formano sequenze cancellabili: è lì che agirebbero le SR di Asperti
- [ ] Tag di safeness fedele in DVR (regola (ii): duplicazione da λ/@) e contrazione di cammini con la condizione
      delle SR, più generale di ADDREV: senza queste due cose le regole della bozza non si possono provare
- [ ] dd3 I I: dopo le 39 famiglie (prima di 100.000 composizioni) il grafo cresce di circa 0,6 nodi per
      composizione; ADDREV scatta circa 1.000 volte, l'ottimizzazione dell'uno circa l'1 %. Classificare i residui
      di quella fase in una copia strumentata

### Test in tre classi (`scripts/test_classes.sh`)

Stato: driver scritto e provato nel cloud il 2026-12-19 (NP 1, 2, 4; PELCR_REV 0 e 1): 0882246 e la patch danno
gli stessi risultati su tutti i test, nello stress 9 crash contro 0. Ogni run passa da un target del Makefile.
Classi: A risultato leggibile (read-back attraverso il backend; riga `Result` per i termini con costanti, solo le
famiglie per quelli con risultato strutturato), B solo il grafo condiviso (JSON e GML dal frontend), C SINK che
conta (frontend con `PELCR_COLD_SINK=count`; job MPI con scarto locale, `make bench`). Dettagli in
`claude/PELCR-frontend-backend.md`, risultati in `OUTPUT/addrev-order-2026-12-19/`.

- [x] Commit di patch, driver ed esempio: 5a1a54f (Marco, 2026-12-19). Restano fuori i CSV cancellati di `LOGS/`
      e `parser.output`
- [ ] Tutti i test su iulia (Marco; dalle sessioni di Claude iulia non si raggiunge). Dopo `git pull`:
      `make gcombustion shared crypto`; `MPIRUNFLAGS` come in MEMORY ("Macchine"); il decoder del read-back:
      `OUTPUT/cloud-transfer/ndpelcr-0f17c0f2.tar.gz` (dal repo ND-PELCRVM, commit 0f17c0f2) copiato e scompattato
      su iulia, `export NDPELCR_PYTHON=<dove>/code/ND-VM-PELCR/python`. Poi le tre invocazioni nell'intestazione
      dello script (tutto a NP 1–128; dd5 in classe C a 16–128 rank; dd6 a 128). Per il confronto: un worktree a
      0882246 con lo stesso script e `pelcrexamples/dd2succ.plcr`, la stessa invocazione, poi
      `scripts/test_classes.sh compare <cartella 0882246> <cartella patch>`

### Paper sui safe operators in DVR: indicazioni per l'agente

Stato: Marco ha chiesto di iniziare dalla sezione 3. Prima prova locale in `agents/paper/sezione-3.md` (2026-12-14). Restano aperti il passaggio alle reti e il trattamento dei moltiplicativi.
- 2026-12-15: il progetto del paper prosegue in `~/marco.live/TEX/2026/Safe-PELCR/`. La bozza in `agents/paper/` è un collegamento. Le note qui sono copie storiche.
- 2026-12-14: Marco chiede i safe per PELCR. Priorità a `agents/paper/teorema-26-pelcr.md` (separazione dei nomi in product1). Nota DVR generale accantonata. Cancellazione e certificato locale aperti.
- 2026-12-14: `agents/paper/sr12-locale-pelcr.md`. Cancellazione bilaterale dimostrata in product1. Il bilancio delle lunghezze esclude residui identici per la cancellazione unilaterale riuscita. Aperta la conservazione di Obs con residui diversi.
Prima della stesura distinguere la commutazione locale dalla conservazione dei prodotti nulli e dei residui.
Un agente scrive una nuova versione della bozza di Marco
"Sharing Graphs, Safe Rules and Directed Virtual Reduction" (`Ped000628.tex`, circa giugno 2000).

**Da leggere prima di tutto**
- `agents/README.md`, `agents/MEMORY.md` (sezione "Safe operators speculativi") e questa ROADMAP.
- `agents/paper/bozza-Ped000628.tex`: copia della bozza. Mancano le figure (`.pstex_t`, `.eepic`), il file
  `affiliation` e i `.bib` (`../INPUTS/...`).
- `agents/paper/note-di-lettura.md`: lettura della bozza, correzioni, definizione di "speculativo" ed esperimenti
  del 2026-12-14 (copia di `claude/PELCR-safe-operators-bozza.md` del progetto claude.ai, che può essere più nuovo).
- Risultati: `OUTPUT/addrev-nocap-2026-12-14/`, `OUTPUT/safe-rules-2026-12-14/` (con la patch sperimentale,
  `PELCR_SAFE=1|2|3|4`), confronto con BOHM e HVM in `agents/hvm/README.md`.
- Fonti esterne, da chiedere a Marco (non vanno nel repo): A. Asperti, J. Chroboczek, "Safe Operators: Brackets
  Closed Forever", AAECC 8(6):437–468, 1997, doi:10.1007/s002000050083 (Def. 13, Teoremi 25–27, pag. 466);
  A. Asperti, S. Guerrini, "The Optimal Implementation of Functional Programming Languages", CUP 1998, cap. 9
  (Def. 9.3.1, Fig. 9.16, Oss. 9.3.3, §9.4, Teorema 9.4.2).
- Per la parte sulla macchina: `h/weight.h` (lettere {x, m}), `symbolic.c` (`product1`, `WeightConcat`),
  `combustion.c` (`NodeCombustion`, ottimizzazione dell'uno), `rev.c` (ADDREV), `agents/ND-PELCR.md`.

**Primo passo: domande e indice per Marco, prima di scrivere**
1. Destinazione e formato (rivista, workshop o arXiv; classe LaTeX; lunghezza). Lingua: inglese come la bozza?
2. Autori e affiliazioni.
3. Contributo centrale: le regole statiche corrette su DVR con dimostrazione, la versione speculativa
   (aggregazione con memoria delle fusioni e scioglimento, soglie B e T), o entrambe.
4. Parte sperimentale: includere i test su PELCR del 2026-12-14, anche quelli negativi? Rifarli su godel o sul Mac?
5. Quanto spazio dare a EOTADD e ADDREV come contrazione dei cammini.

Poi un indice (una riga per sezione: cosa definisce, dimostra o misura) da far approvare. Niente stesura prima.

**Correzioni da fare in ogni caso** (dettagli in `note-di-lettura.md`, "Punti da verificare")
- SR3: condizione h' = h−1 invece di h = h' (così coincide con la regola (3) di Asperti–Chroboczek e il risultato
  è il bracket di peso 2 del libro). SR4, con un croissant sotto, non ha corrispondente nelle fonti: toglierla,
  restringerla o dimostrarla con un argomento in più.
- Proposizione sulle SR: con α0 = !^(n+d) w(i,k) sopra α1 = !^n w(j,h), cammino e arco composto coincidono per ogni
  contro-arco fuori dal livello di α1 solo se 0 ≤ d ≤ h−1. La dimostrazione deve trattare anche il livello di α0.
- Completare il teorema "tag safe ⇒ safe" (riga 931), seguendo il Teorema 9.4.2 del libro; dimostrare o togliere
  lemma e proposizione sulla trasparenza (righe 943–949).
- Regola (ii) del tag in DVR (duplicazione da un λ o da un'applicazione): è il gap che la bozza segnala. I test
  dicono che "compone con un contro-arco che comincia con p o q" non funziona. Se non si trova la traduzione,
  dichiararla problema aperto.
- Refusi e segnaposti: righe 816, 835, 836 (formule), 641–646 (γ e β per lo stesso arco, "FIGURE-amalgamation"),
  165 ("BLA BLA"), 482 ("α if full"), 699–701 (splitness dell'esempio non verificata).
- Figure: ridisegnarle in TikZ, o lasciare un segnaposto esplicito che dice cosa mostrano.
- Bibliografia: nuovo `refs.bib` con le voci citate (Lev78, Lamping90, DanosRegnier93, DPR97, AspertiChr97,
  Petrich84, Girard95, GuerriniTCS99) più Asperti–Guerrini 1998 e PELCR (Pedicini–Quaglia), ogni voce verificata
  su DBLP o sull'editore, senza dati inventati.

**Fatti che il paper non deve contraddire** (numeri solo dai file sopra, con file e data)
- 2026-12-18: questi fatti sono del 14 dicembre. Le misure più recenti stanno in Safe-PELCR (`agents/fusioni.md`,
  `agents/combustioni.md`) e le precisano: il conteggio delle annichilazioni del 14 non separa le discendenze ed
  è superato dalla misura delle discendenze; su 2 2 2 2 I I il limite di ADDREV conta molto (1.661 composizioni
  con le fusioni e limite 32768, contro 52.857 con limite 8).
- In PELCR, senza contrazione dei cammini, ogni peso residuo ha al più una lettera w: le regole safe agiscono solo
  su cammini contratti (oggi solo ADDREV).
- Senza tag le regole danno risultati sbagliati (dd2 su succ/0 dà 2 invece di 256), anche applicate solo dove
  ADDREV fa incontrare i pesi; con il tag tradotto nei due modi provati i risultati sono giusti, ma nessuna regola
  scatta.
- Nei punti d'incontro di ADDREV la lettera di sotto di ogni sequenza cancellabile viene sempre annichilata più
  avanti dal suo duale: non è "chiusa per sempre".
- L'aggregazione senza perdita non riduce le composizioni (ADDREV senza limite: dd4 −0,7 %).
- PELCR non è competitivo con BOHM su dd-n I I: su dd3 I I BOHM fa 1.523 interazioni, PELCR supera 5 GB.

**Regole di lavoro**
- Lavorare in `agents/paper/` (`paper.tex`, `refs.bib`, `figures/`); compilare con `latexmk -pdf`; non toccare
  i sorgenti di PELCR; niente commit né push senza richiesta.
- Ogni enunciato nuovo con dimostrazione, oppure marcato come congettura. Tenere la notazione della bozza (L*,
  dvr, !, w_{i,e}, lift, mux) e la sua struttura dove regge.
- Aggiornare questa voce e la MEMORY a ogni passo (stato, risposte di Marco, decisioni).

**Consegna**
- [ ] Risposte di Marco alle domande e indice approvato
- [ ] `agents/paper/paper.tex` con `refs.bib` e figure, compilato senza errori, con il PDF
- [ ] Elenco delle correzioni fatte rispetto alla bozza e dei punti lasciati aperti

### Frontend e backend

Stato: fase 1 il 2026-11-27 (`frontend-backend` 8ed1dbb; con ADDREV in `addrev-frontend`); verifica con
read-back il 2026-12-09 (`claude/PELCR-frontend-backend.md`, `claude/PELCR-verifica-backend-2026-12-09.md`).

- [x] `make serve NP=… PORT=…`, `make run|nf FILE=… BACKEND=host:porta`; fine del termine come invariante
      (debiti dei lati dei nodi freddi del frontend), non come quiescenza globale
- [x] Verifica: 88 termini con backend di 1–4 rank; con ADDREV 582 termini a 2 e 4 rank, dd2 = 256, dd3 con la
      stessa osservazione (328 cammini)
- [x] Grafo freddo fuori dalla memoria: `PELCR_COLD_SINK=count|<dir>` (0882246, 2026-12-06)
- [ ] Garbage: il backend continua a calcolare il garbage di un termine (kdd); va risolto prima di tenere il
      backend sempre acceso
- [ ] Più canali insieme (pulizia, statistiche e chiavi del costruttore per canale)
- [ ] Costanti e funzioni esterne (compongono sui nodi freddi)
- [ ] Formato dei messaggi portabile e frontend remoto; connessioni dirette dai rank per i risultati grandi
- [x] Frontend SINK con scarto locale nei rank del backend (2026-12-24, su 7512c07; commit da fare sul Mac):
      `PELCR_FRONTEND_SINK=count` nell'ambiente del frontend (`make run FILE=... BACKEND=...`). Protocollo in
      `h/channel.h`: il frontend lo chiede con `CH_SINK` dopo `CH_HELLO` e il suo rank diventa quello del canale più
      `CH_SLOTS` (`ChannelSinks(rk)`: ogni rank lo riconosce dall'indirizzo). Un rank conta e scarta ogni messaggio
      verso i nodi del frontend (archi, EOT, avvisi) dove nasce, e applica a un suo lotto i debiti che il frontend
      avrebbe applicato all'arrivo (`message_debts`, la stessa funzione di `frontend_account`): un cambio netto per
      lato (creatore, chiave, lato). Il lotto va al gateway quando il rank è inattivo da 20 ms o ha 65.536 lati
      (`MPI_Isend`, tag `CHANNEL_DEBTS_TAG` 21: l'ordine dei lotti di un rank resta); il gateway, se inattivo, lo
      somma al suo (si annullano +1 e -1 fatti su rank diversi), se occupato manda prima il suo e poi quello così
      com'è; ogni lotto è un blocco `CH_DEBTS` che il frontend applica intero prima di guardare il bilancio.
      Perché è sicuro: alla fine di un blocco il bilancio è quello che avrebbe dato il flusso degli archi in un punto
      in cui ogni rank ha mandato un prefisso del suo flusso; con il lato (non totali +k e -j per rank) uno zero lì è
      uno zero del flusso, e il +1 di un nodo creato precede nello stesso rank il -1 dell'arco che ha composto.
      La tabella dei debiti del frontend ora tiene solo i lati sbilanciati (un lato tornato a 0 esce). Contatori del
      termine (`CH_STATS`, 20 valori): archi, EOT, altri messaggi scartati, byte dei record non mandati, debiti per
      tipo, cambi netti al gateway e sul canale; il frontend li somma ai suoi in `cold graph out of memory` e stampa
      `frontend sink` e `frontend sink debts`. Controlli di protocollo nei log: `changes of debts after the end of
      the term` (frontend) e `still in the batch at the end of the term` (rank): mai visti.
      Test: `scripts/prova-fsink.sh` (local = `make bench` con `PELCR_COLD_SINK=count`, front = frontend con
      `PELCR_COLD_SINK=count`, fsink; poi termini ripetuti su un backend, alternati a un frontend senza sink, e
      read-back con `make nf BACKEND=...`). Nel cloud (2 core, oltre NP=2 con `--oversubscribe`), tutti ok:
      dd3 e dd4 a NP 1, 2, 4, 8 con PELCR_REV 0 e 1 (98 righe); NP 16, 32, 64 su dd3 e dd4; dd5 a NP 1, 2, 4, 8,
      16; termini ripetuti a NP 2, 4 (20 run ciascuno), 8 (con dd5), 32; read-back di dd2, 2I, ki, d4 attraverso
      backend che avevano servito canali con il sink, uguale a quello senza backend. Famiglie uguali nei tre modi;
      con PELCR_REV=0 gli archi freddi identici (dd3 7.293, dd4 1.584.302); a NP=1 anche le composizioni (dd5
      36.031.372 composizioni e 14.247.997 archi freddi nei tre modi). Traffico: dd5 a NP=1 80.277 cambi di debito
      invece di 14,25 M record di archi; dd4 PELCR_REV=0 a NP=1 4.669 invece di 1,58 M; dd5 a NP 2-16 da 1,8 a
      7,2 M cambi di 24 byte invece di 2,6-5,8 M record di archi (0,47-0,81 GB non mandati). Tempo a lavoro fisso
      (dd4 PELCR_REV=0, NP=2): front 7,2-8,6 s, CPU del backend 11,5-14,1 s; fsink 6,1-7,0 s, 10,3-12,0 s. A NP=1
      dd5 il sink costa l'8 % (41,6 contro 38,4 s: l'unico rank fa 28 M cambi di debito, che con front fa il
      frontend su un altro core). Limiti: il +1 e il -1 di un lato nascono quasi sempre su rank diversi, quindi a
      NP >= 4 i cambi sono 1-1,45 volte gli archi freddi (record piccoli, nessun messaggio nella coda del
      frontend); il garbage di un termine (kdd) che continua dopo la sua fine resta un problema noto, anche senza
      sink. Da fare su iulia (non raggiungibile dal cloud): `FILES=dd5.plcr NPS="16 32 64 128 256" REVS=1
      TERM_NPS=128 TERM_FILES="dd3.plcr dd4.plcr dd5.plcr" REPEAT=3 scripts/prova-fsink.sh` e `FILES=dd6.plcr
      NPS="128 256" REVS=1 TERM_NPS= RB_FILES= RUN_LIMIT=7200 LIMIT=7200 scripts/prova-fsink.sh`; poi compilare sul
      Mac (clang). Risultati del cloud in `OUTPUT/prova-fsink/cloud-20261224.tgz`
- [x] Frontend con la sintassi di Lean, strada 1, solo la sintassi (Marco, 2026-12-19; non committato, patch in
      `OUTPUT/cloud-transfer/lean-frontend.patch`): `lean.fl`, `lean.y`, `h/lean.h`, scelto dall'estensione `.lean`
      in `#open` e in `make run|nf FILE=lean/x.lean` (anche `LEANEXPR='...'`); `make nf` stampa la forma normale
      anche come `fun v0 v1 => ...`. Esempi e frammento in `pelcrexamples/lean/` (README). `make test-lean
      [BACKEND=...]`: 19/19 gemelli `.plcr` con la stessa forma normale e le stesse statistiche a un rank
      (dd3, dd4 solo statistiche); attraverso il backend 17/17 a NP 1, 2, 4 con PELCR_REV 0 e 1. Provato nel cloud
      con Bison 3.8.2 e flex 2.6.4
- [ ] Lean: compilare sul Mac (Bison 2.3) e lanciare `make test-lean`; poi commit dei file nuovi per nome
- [ ] Lean: controllare con Lean 4 che gli esempi tipabili siano file Lean validi (`pelcrexamples/lean/PELCR.lean`
      con `axiom choice`); nel cloud l'installazione di Lean non è stata permessa
- [ ] Lean, strada 2: metaprogramma che esporta le `Expr` senza tipi (`#pelcr t`); numerali, `if`, `match` quando
      il backend accetterà le costanti

### Dati distribuiti (serve al confronto completo con BOHM)

Stato: disegno del 2026-12-12, nessun codice (`claude/PELCR-dati-distribuiti.md`). Decisioni di Marco:
frammento a un argomento verificato in anticipo; ogni dato ha un rank ospite fisso, nome (ospite, indice);
f(x) si calcola sull'ospite di x; all'incontro gli archi si riallocano sull'ospite (meccanismo tipo ADDREV);
garbage con messaggi di decremento all'ospite; libreria delle funzioni linkata su ogni rank.

- [ ] Controllo del frammento al parsing (`BuildF2Arg`, `BuildXF2Arg`)
- [ ] Tabella delle funzioni comune a tutti i rank
- [ ] Nome globale del dato nella lettera X (oggi 18 bit di indice)
- [ ] Riallocazione all'incontro funzione–dato, compreso il caso dei nodi freddi
- [ ] Misura proposta: incontri KONST–FUNC remoti a 1, 2, 4 rank

### Prestazioni e parallelismo

Limite (2026-12-30, MEMORY): il tempo a p rank non scende sotto il massimo fra lavoro / p e catena critica ×
latenza di un livello. dd7 con hold: 6 M livelli × 16 µs ≈ 96 s, il tempo misurato a 127 rank (95,9 s). Le leve:
latenza per livello (memoria condivisa nel nodo, catena critica sullo stesso rank), catena più corta (safe,
fusione), più termini insieme nel backend.

- [ ] Canale fra rank in memoria condivisa (proposta di Claude, 2026-12-31; Marco: prima dei safe conviene
      abbassare il costo della comunicazione, perché i safe riducono comunque il parallelismo potenziale; nel piano
      del 2027-01-01 va fra le ottimizzazioni strutturali del backend, dopo safe fresh e trasporto pigro). Un salto
      della catena critica costa circa 20 µs e le opzioni del ciclo spostano il tempo fra buffer, viaggio e coda
      senza ridurlo. Proposta: su una macchina sola un anello per rank ricevente in una finestra MPI-3 condivisa
      (`MPI_Win_allocate_shared`), una copia sola (niente buffer di `MPI_Bsend`, niente vader, niente matching), ordine
      per coppia di rank conservato, anello pieno → coda locale (niente più `MPI_ERR_BUFFER`), ricezione dopo ogni
      azione, aggregazione tolta. Prima un micro-benchmark di ping-pong su iulia (stesso socket e fra socket),
      poi un'interfaccia unica per invii e ricezioni con l'implementazione MPI di oggi, poi `PELCR_CHAN=shm`.
      Marco (2027-01-02): lasciare MPI restringe alle macchine con memoria condivisa e si perde in portabilità:
      MPI resta; le implementazioni sfruttano già la memoria condivisa (Open MPI vader/sm, UCX, MPICH CH4). La
      finestra MPI-3 condivisa solo se, dopo i passi sotto, il costo di una chiamata MPI pesasse ancora.
- [x] Il pavimento di MPI sulle macchine di Marco (2027-01-02, "ok facciamo queste misure"): `make bench-mpi NP=...`
      (`tests/mpi_pingpong.c`, patch 0037): ping-pong fra il rank 0 e un rank sullo stesso core, sullo stesso socket e
      sull'altro socket, con `MPI_Send`, `MPI_Bsend` e `MPI_Isend` ricevuti come PELCR (`MPI_Improbe` + `MPI_Mrecv`),
      messaggi da 64 B a 64 KB; poi un gettone intorno a tutti i rank. Su iulia: con i `MPIRUNFLAGS` di
      `Makefile.iulia`, poi con `--mca pml ucx` se c'è; prima `ompi_info | grep -i -E "btl|pml|ucx|xpmem|knem|cma"`.
      Nel cloud (Open MPI 4.1.6, 2 core): `MPI_Send` 64 B 0,16 µs, `MPI_Bsend` ricevuto come PELCR 0,37 µs, gettone
      0,34 µs per salto: circa 60 volte sotto i 20 µs di un salto della catena critica. Se iulia conferma, il
      tempo è nel ciclo di PELCR (lotti di `FunInteraction`, aggregazione, copia di `MPI_Bsend`, sondaggio) e nel
      costo di un'azione in parallelo, non in MPI. Misura di Marco (`OUTPUT/bench-mpi-20270102-173053.txt`, 256 rank,
      2 socket × 64 core × 2 thread, Open MPI 4.1.4, flag di `Makefile.iulia`), 64 B, mediane: stesso socket
      `MPI_Send` 0,29 µs, `MPI_Bsend` ricevuto come PELCR 0,94, `MPI_Isend` 0,83; altro socket 1,29 / 1,74 / 1,74;
      stesso core 0,37 / 1,82 / 1,53; gettone su 256 rank 1,4-1,6 µs per salto. Confermato: MPI fa 1-2 µs su 20.
- [ ] Dove va il tempo del ciclo (Marco, 2027-01-02: "si"; patch 0039, spenti per default). `PELCR_LOOPSTAT=1`:
      per ogni giro del ciclo (ServeLoop, ComputeResult) il tempo diviso in ricezione, azioni, invii a fine lotto,
      hold e resto; giri con e senza azioni con l'istogramma della durata; pause; pacchetti ricevuti e spediti, per
      quale causa (pieno, timeout, fine lotto) e quanto ha aspettato il primo record; lotti. Nel riepilogo del
      termine del frontend (righe `loop`), e per rank in una corsa semplice. `PELCR_RECV_POST=k`: i pacchetti
      ricevuti da k ricezioni persistenti preparate in anticipo, controllate nell'ordine in cui sono state
      preparate, invece di `MPI_Improbe` + `MPI_Mrecv` (stesso ordine fra due rank; `make bench-mpi`: 0,94 µs contro
      0,29 nello stesso socket). Risultati su iulia (dd7 a NP 127, legati ai core, MEMORY): il giro vuoto costa
      0,9 µs (0,65 con `PELCR_RECV_POST`) ed è l'85 % del tempo; un'azione in parallelo 1,9 µs contro 0,33 a 1 rank;
      un EOTADD aspetta 5,2 µs nel buffer, 9,0 in viaggio, 4,7 in coda (con le ricezioni preparate il viaggio scende a
      7,4 e il tempo utile del 6,5 %). La misura stessa costa circa il 20 %.
- [ ] Giro vuoto senza sprechi, senza cambiare l'ordine (Marco, 2027-01-02: "ok"; patch 0041, `PELCR_LEAN=1`,
      spento per default): a fine lotto solo i buffer non vuoti (mappa di bit `outdirty`, letta in ordine crescente
      di rank: gli stessi invii nello stesso ordine), il sondaggio delle statistiche sui rank non gateway ogni 64
      giri, gli orologi del backend solo nei giri che possono fare qualcosa e la fine della finestra di spin cercata
      ogni 16 giri vuoti. Da misurare su iulia senza strumentazione, dd7 a NP 127 legati ai core: default, `lean`,
      `post` (`PELCR_RECV_POST=16`), `postlean` (tutti e due); se `postlean` vince senza sovrapporsi al default,
      i due diventano default dopo un test generale (dd5, dd6, dd7 a 1, 16, 64, 127) e `test_classes.sh`.
- [ ] Il costo di un'azione in parallelo (1,9 µs contro 0,33): profilo con `scripts/prova-profilo.sh` legati ai core.
- [ ] Solo dopo, l'ordine: i messaggi remoti spediti a fine azione invece che a fine lotto (oggi 2,4 record per
      pacchetto e 5 µs di attesa), gli EOTADD per primi.
- [x] Mappatura dei rank su iulia: la prova generale del 2027-01-01 (thread hardware, flag di vader) dà dd7 a NP 127
      in 184,6 s; il 2026-12-30, legati ai core (`--bind-to core --map-by core`), 95,8-99,1 s; il 2027-01-02 legati ai
      core 103,1 s. Con la mappatura per thread hardware due rank stanno su un core già a NP 127 (`make bench-mpi`:
      sullo stesso core il sondaggio dell'altro thread porta un messaggio da 0,37 a 1,5-1,8 µs). Fino a 127 rank:
      legati ai core.
- [ ] Poi, restando con MPI: invio senza la copia di `MPI_Bsend` (buffer preallocati per destinazione e
      `MPI_Isend` completata dopo), sondaggio più frequente legato alla misura del lavoro (l'invio immediato del
      2026-12-30 faceva il 13 % di lavoro in più per l'ordine degli ADDREV), `BookTable` con chiavi in linea.

Diagnosi del 2026-12-19 ("non c'è più speedup"; `OUTPUT/speedup-2026-12-19/risultati.txt`): non è una regressione
(bisezione su dd4 a 1 e 2 rank da 2fdae2f a 5a1a54f: 2 rank sempre più lenti di 1). A 2 rank ogni azione costa
circa il doppio (BookTable, cache miss sul nodo destinazione, impacchettamento, copia di `MPI_Bsend`, progressione
di Open MPI) e in più c'è la ricezione: il guadagno comincia da 4–8 rank (iulia: dd4 senza ADDREV 2,6 volte a 8).
I termini sequenziali (p333rs, catena di succ) rallentano sempre. In Safe-PELCR dd3 I I ha un budget per rank:
i tempi non si confrontano fra NP, le composizioni al secondo sì (cap 8: 5,5 volte a 8 rank).

- [ ] `make bench` misura la fine con un ciclo `sleep 1`: tempi a passi di circa 1 s, inutili per dd4. Prendere il
      tempo all'uscita di mpirun (tocca il Makefile: serve il consenso di Marco)
- [ ] Aggregazione dei messaggi a molti rank (2026-12-19, `OUTPUT/aggregazione-2026-12-19/risultati-cloud.txt`):
      il timeout è di 60 azioni locali per destinazione e a fine batch si svuotano tutti i buffer, quindi le
      azioni per messaggio MPI scendono da 31 (2 rank) a 3 (16 rank) e a 128 rank quasi ogni azione remota è un
      messaggio; in più il controllo dei timeout costa O(p) per azione. `scripts/patches/aggregazione.patch`
      (variabili `PELCR_AGG_*`, default = oggi) riduce i messaggi per composizione di 3–4 volte a 4–16 rank,
      famiglie invariate. iulia, 19 dicembre (dd5 con ADDREV, `OUTPUT/aggregazione-2026-12-19/iulia-20261219-1926.txt`):
      1,2 messaggi MPI per composizione a 64 e 128 rank (ipotesi confermata); composizioni al secondo +10–50 % con
      le varianti, ma con ADDREV il lavoro cambia con i tempi dei messaggi (a 128 rank 45–50 M → 90 M composizioni).
      `scan16` è più veloce a 64 e 128 rank. Senza ADDREV (lavoro fisso, `iulia-20261219-1932-rev0.txt`): `tickp`
      1,39 / 1,48 / 1,19 volte più veloce a 32 / 64 / 128 rank (dd5 128 rank 84,7 → 71,3 s), messaggi per
      composizione da 1,19 a 0,61 a 128 rank. Da 32 a 64 rank quasi niente, da 64 a 128 quasi il doppio:
      provare `--map-by socket` (con `--map-by core` 32 e 64 rank stanno su un socket)
- [ ] Posizione dei nodi nuovi (LightProcess7). Oggi un rank a turno se sembra meno carico: quasi ogni arco nuovo
      attraversa i rank (1,8 azioni remote per composizione a 16 rank). La località pura mette tutto il lavoro su
      un rank. `PELCR_PLACE=5` (rank di una sorgente, altrove solo verso un rank con meno della metà del carico)
      nel cloud dimezza le azioni remote con ADDREV (1,87 → 0,94 a 16 rank) con bilanciamento simile; con
      `tickp` i messaggi MPI per composizione calano di 3 volte. Varianti `place` e `placetickp` in
      `scripts/aggregazione.sh`. iulia, dd5 senza ADDREV (`iulia-20261219-2138-place.txt`): `place` 158,8 / 75,2 /
      37,8 s a 32 / 64 / 128 rank contro 204,9 / 187,2 / 84,7 di oggi (2,2–2,5 volte a 64 e 128), azioni remote per
      composizione circa 1,0 invece di 1,8, bilanciamento 1,03–1,10; `placetickp` simile a 64 e 128 rank ma 267 s
      a 32. Read-back validato nel cloud con `PELCR_PLACE=5` (2 e 4 rank, REV 0 e 1: 12 test, 0 FAIL, forme
      normali identiche; `cloud-validazione-place.txt`). dd5 con ADDREV (`iulia-20261219-2201-rev1.txt`):
      composizioni al secondo 1,65 / 1,73 volte a 64 / 128 rank, azioni remote dimezzate, bilanciamento migliore;
      il lavoro però sta su due valori (circa 45–50 M o 89–97 M composizioni) a seconda della run.
      **dd6 a 128 rank con `place` (19 dicembre): 3528,9 s contro 5529,5 s del 7 dicembre** (1,57 volte meno),
      25,5·10⁹ composizioni (+6,7 %), 7,24 M al secondo (1,67 volte), 226 famiglie
      (`iulia-20261219-2202-dd6-place.txt`). **A 256 thread hardware: 2142,9 s**, 25,0·10⁹ composizioni,
      11,67 M al secondo (`iulia-20261219-2326-dd6-256.txt`). Con `btl_vader_free_list_max 32768` (20 dicembre):
      **1601,7 s**, 23,97·10⁹ composizioni, 14,97 M al secondo; una run sola per configurazione, quanto venga
      dalla lista di vader è da confermare. Restano circa 1,0 messaggi MPI per composizione
      a 128 rank.
- [x] `place` nei sorgenti (2026-12-20, con il consenso di Marco; commit 0cccf3e): `LightProcess9`
      in `distribution.c` accanto a LightProcess7 (nodo sul rank di una sorgente, travaso verso rank con meno
      del 50 % del carico), `PlacementSetup` (`PELCR_PLACE=0` torna a LightProcess7, `PELCR_PLACE_RATIO`);
      in `combustion.c` i timeout dei buffer controllati ogni 16 azioni (`PELCR_AGG_SCAN`, 1 = prima) e le
      varianti sperimentali spente (`PELCR_AGG_FLUSH`, `PELCR_AGG_TICK`, `PELCR_AGG_TICK_PER_RANK`).
      Applicato con `OUTPUT/aggregazione-2026-12-19/place_edit.py` sopra le modifiche dell'altro agente.
      `scripts/aggregazione.sh`: varianti `old` (prima) e `default` (build). Validato nel cloud sul working tree
      (`cloud-validazione-sorgenti.txt`). Commit delle sole modifiche di `place`, senza il lavoro dell'altro
      agente: `git apply --cached OUTPUT/aggregazione-2026-12-19/place-sorgenti.patch`, poi commit
- [ ] Aggregazione a 128 rank: circa un messaggio MPI per composizione anche con `place`
- [ ] Ridurre il costo di un arco remoto: BookTable con chiavi in linea (indirizzamento aperto) invece di voci
      allocate una per una; meno copie (oggi buffer di `MPI_Bsend` più copia di vader)
- [ ] Safe-PELCR: rifare la misura di iulia con la rifusione all'arrivo e un budget totale (non per rank)
      (2026-12-19: `ranks.sh` con budget totale e `ranks_report.py` con le composizioni al secondo pronti e provati
      nel cloud su 1 e 2 rank; da mettere in Safe-PELCR, poi la run su iulia la lancia Marco)

- [ ] Dopo la separazione dei contatori, confrontare `PELCR_REV_CAP` e `NP` usando sia i tempi sia il lavoro per
      categoria; il solo `edge_compositions` non distingue l'effetto dell'aggregazione da quello della schedulazione
      distribuita.
- [x] Corretto il significato dei contatori local/backend (2026-12-27): `edge_compositions` conta in entrambi
      i casi i tentativi ordinari prima di `product()` in `NodeCombustion`; `serve_counters` legge quel valore
      e `serve_term_end` lo somma sui rank. Non e' un sottoinsieme filtrato dal sink. Gli archi freddi scartati
      misurano messaggi eliminati, non composizioni sul grafo freddo; ADDREV ha un contatore separato.
- [x] Raccolte tre coppie local/fsink su iulia (2026-12-27): local 326--557M composizioni, fsink 75--275M,
      famiglie sempre 226. Dati e percorsi in MEMORY; osservata dispersione, non ancora dimostrata la causa.
- [x] Verificati su dd6 binario/opzioni, raccolta/reset, confini e terminazione (2026-12-27, MEMORY): fsink completo
      (composizioni fallite 8.399.051 e saldo dell'uno identici nei tre run, 0 nodi caldi, debiti in pareggio);
      confini dei tempi diversi fra local e fsink, ora `computation time` con gli stessi confini. Difetto: il
      backend ignorava `PELCR_PLACE*` e `PELCR_AGG_*` (corretto, default invariati).
- [x] Diagnosi a 1 rank: la maggior parte degli unari perde ADDREV perché il loro EOT arriva da solo, dopo
      (`rev_missed`; dd5 8,22 M mancati contro 1,50 M inviati).
- [x] Esperimenti a una variabile con le opzioni esistenti nel cloud (dd4 NP=4, 6 run): mediane entro il 12% circa,
      dispersione 8-17% per tutte; nessuna la riduce.
- [x] Politica sperimentale `PELCR_HOLD=1` (spenta per default): l'ultimo arco verso ogni seminodo aspetta il suo EOT,
      ordine per seminodo invariato. Nel cloud: dd4 NP=4 53,2 k composizioni (cv 0,1%) contro 193 k (cv 8,4%);
      dd5 a 1 rank 1,07 M contro 36,0 M; dd6 a 1 rank 24,5 M in 9,1 s, 226 famiglie. Più `canon_merge`
      (`symbolic.c`, stessi risultati, niente bubble sort sui pesi lunghi).
- Test da fare con `PELCR_HOLD` (2026-12-27), in quest'ordine. Prima `git am OUTPUT/patches-hold/*.patch` sul Mac e
  push; su iulia `git pull --ff-only` e solo il pane `dd6:0.0`, verificato libero, senza altri PELCR in esecuzione
  (`pgrep -u $USER -fa combustion`) né carichi concorrenti (`uptime`). `scripts/prova-hold.sh` stampa ogni comando
  e scrive `results.csv` e `summary.txt` in `OUTPUT/prova-hold/<host>-<data>/`; una configurazione è
  `"etichetta|VAR=valore,VAR=valore"` (senza spazi). Valori attesi e criteri in MEMORY.
- [x] T1, regressione deterministica a 1 rank (il lavoro a 1 rank non dipende dai tempi, i numeri devono essere
      quelli del cloud). Passato su iulia il 2026-12-27 per dd5 e dd6 (MEMORY); dd4 con `PELCR_REV=0` non ancora: `FILE=dd5.plcr NP=1 REPS=1 MODES=local NOGATE=1 scripts/prova-hold.sh` (default e hold);
      `FILE=dd6.plcr NP=1 REPS=1 MODES=local NOGATE=1 CONFIGS="hold|PELCR_HOLD=1" scripts/prova-hold.sh`;
      `FILE=dd4.plcr NP=1 REPS=1 NOGATE=1 CONFIGS="rev0|PELCR_REV=0 rev0hold|PELCR_REV=0,PELCR_HOLD=1" scripts/prova-hold.sh`.
- [ ] T2, gate: `scripts/prova-hold.sh` lo fa per primo (dd6 fsink NP=256 con hold: ok, 226 famiglie, 0 nodi caldi,
      nessun errore di protocollo, tempo del termine entro 88 s). Se non passa, ci si ferma e si guarda il log.
      Con hold dd7 va meglio a NP=16 che a 256: gate e T3 vanno rifatti anche a NP=16 (`NP=16`).
- [ ] T3, confronto dd6 NP=256 default/hold, local e fsink, backend nuovo per run: `scripts/prova-hold.sh` (REPS=3;
      meglio `REPS=5` se c'è tempo). Mediana, minimo, massimo e dispersione di composizioni, ADDREV, mancati, archi
      freddi, tempo di calcolo e memoria di picco.
- [ ] T4, le opzioni a una variabile sul backend (prima del 2026-12-27 non le leggeva):
      `CONFIGS="default| onepref2|PELCR_ONEPREF=2 place0|PELCR_PLACE=0 ratio10|PELCR_PLACE_RATIO=10 cap4|PELCR_REV_CAP=4
      mirror0|PELCR_MIRROR=0 aggflush0|PELCR_AGG_FLUSH=0" MODES=fsink REPS=3 NOGATE=1 scripts/prova-hold.sh`.
      Poi le stesse sopra hold (`hold|PELCR_HOLD=1 holdplace0|PELCR_HOLD=1,PELCR_PLACE=0 ...`): contano ancora?
- [x] T5, scala con hold, dd7 local a NP 1-256 (2026-12-27, MEMORY): lavoro quasi costante, il tempo migliore a
      NP=16 (163,9 s contro 227,2 s a 1 rank, speedup 1,39), poi peggiora fino a 306 s a NP=256.
- [ ] T10, ampiezza e inattività su iulia (patch del 27 pomeriggio: `idle time`, `queue of actions`, messaggi remoti per
      composizione e sbilanciamento nel riepilogo): `for np in 1 8 16 32 64; do FILE=dd7.plcr NP=$np REPS=3 MODES=local
      NOGATE=1 CONFIGS="hold|PELCR_HOLD=1" scripts/prova-hold.sh; done`. Dice se il limite è l'ampiezza (coda per rank
      piccola, inattività alta già a NP basso) o il costo dei messaggi; lo stesso per dd6 (`FILE=dd6.plcr`).
- [ ] T11, piazzamento sperimentale contro `LightProcess9` a NP 16 e 32, con hold: `FILE=dd7.plcr NP=16 REPS=3 MODES=local
      NOGATE=1 CONFIGS="hold|PELCR_HOLD=1 sys|PELCR_HOLD=1,PELCR_PLACE=2,PELCR_SYSTOLE=1000:1000
      phases|PELCR_HOLD=1,PELCR_PLACE=3" scripts/prova-hold.sh`. Nel cloud non si misurano i tempi.
- [ ] Politica a fasi (`PELCR_PLACE=3`): trovare un segnale dell'espansione che con hold funzioni (la coda non basta);
      con `PELCR_PHASE_TRACE=k` si vede l'andamento per rank.
- [ ] Se l'ampiezza è il limite: cercare il parallelismo fuori dal termine singolo (più termini insieme sul backend,
      come nell'architettura con più frontend) o con un compromesso fra lavoro e ampiezza (hold solo in parte).
- [ ] T6, tempo per composizione local contro fsink a lavoro quasi uguale (dati di T3 con hold): se il local resta
      circa 4 volte più lento anche dentro il programma, misurare il protocollo di terminazione del local (avvisi al
      rank 0, controllo O(NP²)) e il traffico prima di cambiare qualcosa.
- [ ] T7, correttezza su iulia con e senza hold: `PELCR_HOLD=1 scripts/test_classes.sh` e `scripts/test_classes.sh`
      (A, B, C a NP 1 2 4, REV 0 1, stress dd2succ a NP 4 e 8): verdetti, famiglie, forme normali e costanti identici
      fra le due. Poi read-back a NP alto con hold: `PELCR_HOLD=1 CLASSES="A B" NPS="16 64" REVS=1 REPS=1 scripts/test_classes.sh`.
- [ ] T8, batteria completa con hold, come quella del 2026-12-26 con `PELCR_HOLD=1` davanti
      (`scripts/compare_pelcr_architecture.sh`: gate dd6 backend e local entro 110 s, FFI e GMP a NP=1).
- [ ] T9 (facoltativo, Mac 16 core): `FILE=dd5.plcr NP=16 REPS=5 scripts/prova-hold.sh`.
- [ ] Decisione (Marco): `PELCR_HOLD` diventa il default se T7 e T8 passano e in T3 mediana e caso peggiore di hold
      stanno sotto il default senza crescita della memoria; altrimenti resta un'opzione.
- [ ] Curva di speedup della versione attuale su godel:
      `PELCR_REV=1 PELCR_COLD_SINK=count make bench TESTFILE=dd5.plcr NPS="1 2 4 8 16 32 64" OUTDIR=OUTPUT/bench-rev1`
      e lo stesso con `PELCR_REV=0` e `OUTDIR=OUTPUT/bench-rev0`
- [ ] Buffer di `MPI_Bsend` a dimensione fissa: `MPI_ERR_BUFFER` a 2 e 4 rank su dd5
- [ ] Blocchi aggregati da circa 4 KB, così i messaggi stanno sotto il limite eager standard (oggi su iulia
      servono i flag vader, vedi MEMORY)
- [ ] `FREE_HOT_BOOKTABLE_ENTRIES` = 1 validato a scala; allocatore a blocchi per nodi, archi e voci
- [ ] Passando da 1 a più rank ogni rank compone circa 5–7 volte più lentamente (messaggi remoti)

### Confronti con altre implementazioni

Stato: HVM4, HVM2/Bend e BOHM 1.1 confrontati il 2026-12-12 (`agents/hvm/README.md`).

- [x] HVM (Lamping senza oracolo) sbaglia o va in crash sulla famiglia dd; sul frammento "ammissibile" è
      corretto e molto più veloce di PELCR
- [x] BOHM 1.1: stesse famiglie; su dd-n I I molto più efficiente (safe operators)
- [ ] Confronto completo con BOHM: serve l'aritmetica distribuita (sopra)
- [x] Istruzioni per rifare i confronti (2026-12-27): `scripts/run_bohm.sh` rifà BOHM da zero (52d826a, stessi numeri
      del 12-12); versioni, comandi e risultati di BOHM, HVM4 e HVM2/Bend in MEMORY.
- [ ] Riportare `agents/hvm/` nel repo (il 2026-12-27 è nello stash `stash@{0}`) e togliere dagli script i percorsi del
      cloud; annotare il comando di Bend se si rifà HVM2.
- [ ] Idea: evitare il bookkeeping sui sottotermini tipabili in EAL (Baillot–Coppola–Dal Lago); il parser per i
      λ-termini tipabili in EAL e in DLAL è in "Termini di ELL e LLL"

### NDPELCR: choice non deterministica secondo l'articolo ND-PELCR

Stato: avviato il 2026-10-30, branch `non-deterministico`; dettagli in `agents/ND-PELCR.md`.

- [x] Commit dei file non versionati (`9fed48c`) e branch `non-deterministico`
- [x] Algebra dinamica Λ*_nd = Λ*⊗Λ* in `symbolic.c` (coppie `u1|u0`, generatori di choice `c(h,1)`)
- [x] Parser: `[t + u]` (`parser.y`), costruttore `BuildChoice`, codici nuovi per le copie dei `#def`
- [x] Read-back: dump JSON nativo (`-readback`), pesi di Λ*_nd e variabili libere nell'adattatore Python
- [x] Verifiche: regressione deterministica, 48 termini fissi + 400 casuali (read-back = nf, Obs = EX),
      run interrotte di (δ)[I⊕δ], run parallele, confronto con il prototipo Wolfram (Mathics)
- [x] Read-back con più rank: attraverso un backend, o con `PELCR_COLD_SINK=<dir>` e
      `agents/readback/pelcr_cold_to_json.py` (2026-12-06)
- [ ] Decoder del read-back in C (ora in Python, codice dell'articolo)
- [ ] Simboli esterni `X(...)` con le choice

### Grafo di esecuzione di (δ)(δ)2 come sfondo del sito web

Stato: avviato il 2026-10-29; immagini pronte, manca la scelta.

- [x] Individuare l'esempio: `pelcrexamples/dd2.plcr`
- [x] Compilare PELCR (cloud, `Makefile.linux`) ed eseguire `dd2.plcr`: termina senza errori (2026-10-29)
- [x] Verificare la forma normale con il read-back della VM Python di ND-PELCR: numerale di Church 256 (2026-10-29)
- [x] Read-back dell'output della run C: adattatore in `agents/readback/` (gdb -> JSON -> decoder di ND-PELCR); dd2 dà 256 (2026-10-29)
- [x] Decidere cosa rappresentare: grafo di dd2 a metà esecuzione (245 di 482 composizioni) (2026-10-29)
- [x] Emettere il GML senza modificare i sorgenti: `#write "<prefisso>" ; #trace ;` (snapshot a ogni one-optimization)
- [x] GML in `GML/`: `dd2_mid_245of482` (.gml, .clean.gml, .graphml per yEd) e `dd3_early_380` (112 nodi, 130 archi)
- [x] SVG/PNG per lo sfondo: `agents/gml/gml_to_background.py` (layout neato, varianti chiaro/scuro/pelcr, pesi come etichette)
- [x] Immagini in `OUTPUT/website/` (SVG + PNG 2560x1440 trasparenti, `anteprima.png`) (2026-10-29)
- [ ] Scelta della variante e inserimento nel sito (Marco)

## Difetti noti

- Dopo un errore di sintassi in un `.plcr` il parser ripete l'errore all'infinito: 5 GB di log in un minuto
  (2026-12-30). `mult` e `Mult` sono parole riservate (moltiplicazione) e non si possono usare come nomi.
- Grafi di `pelcrexamples/inputs`: `expold`, `f2_4` e `pred2` vanno in segfault in `EotArrival`, `dd5Iq` in
  `NodeCombustion` (2026-12-30); la versione del 2006 esegue `expold`.
- Un grafo GML letto da un frontend (fsink, `prova-hold.sh` con `MODES=fsink`): il backend va in segfault in
  `StoreBookedAddress` (`table_iget`, indirizzo 0x4), già con `inputs/expexp3bis.plcr` a 2 rank (cloud,
  2026-12-31). In locale lo stesso grafo va a 1, 2, 3 e 4 rank.
- `MPI_ERR_BUFFER` (buffer di `MPI_Bsend` a dimensione fissa, 150 buffer di aggregazione): anche una variante di
  `expexp3bis` con 64 copie dell'intero esterno a 2 rank, 2 run su 2 (a 3 e 4 rank va; cloud, 2026-12-31).
- Terzo termine di `longid` (`rec` con `if`) a più rank: si blocca.
- `kdd` con `-fires` va in segfault a -O0 (non a -O2); su un processo kdd non termina (garbage dell'argomento
  divergente cancellato).
- La riga `Result:` a più rank era inaffidabile: un pezzo di riga di un altro rank poteva finirci dentro (corretto
  nella patch 0034, una sola scrittura). Con funzioni esterne stampa ancora l'ultima costante creata, anche a un
  rank: d3triple_f dà 28 con PELCR_REV=0 e 1027 con PELCR_REV=1 (la tripla è (28, 527, 1027)).
- ADDREV a più rank: raramente un peso supera MAXLETTERS (64) in `WeightConcat` ("weight too long"): il cap vale
  solo per B e i pesi BA crescono. Visto su 2dd3, difficult e una volta su dd4 a 2 rank attraverso il backend
  (2026-12-20, non ripetuto in 110 run).
- Backend condiviso: il garbage di un termine con cancellazione continua dopo la fine del termine ed entra nei
  contatori dei termini successivi (famiglie, `hot nodes left`): ki 3 o 4 famiglie, dd2 dopo k2i 15.
- Un file con più termini su un processo: dopo il primo termine 0 composizioni (attraverso un backend sono giusti).
- `print.c`, `write_buffer`: avanza con `% MAXPENDING` invece che con `% capacity` (vedi MEMORY).

## Completato

- 2026-12-19: frontend Lean, strada 1 (`lean.fl`, `lean.y`, `h/lean.h`, `pelcrexamples/lean/`, `make test-lean`),
  non committato.
- 2026-12-20: dd6 in 1601,7 s a 256 thread hardware con `place` e `btl_vader_free_list_max 32768`.
- 2026-12-19: dd6 in 2142,9 s a 256 thread hardware e in 3528,9 s a 128 core, con la posizione dei nodi
  `place` (prima 5529,5 s a 128 core).
- 2026-12-19: 5a1a54f, `addrev-order.patch` (5 file) verificata nel cloud;
  driver dei test in tre classi `scripts/test_classes.sh`; esempio `pelcrexamples/dd2succ.plcr`.
- 2026-12-12: confronti con HVM4, HVM2/Bend e BOHM 1.1 (`agents/hvm/`); disegno dei dati distribuiti.
- 2026-12-09/10: verifica di backend + frontend con read-back; tempi contro 8dec19d; speedup nel cloud.
- 2026-12-07: dd6 completo per la prima volta, su iulia: 128 rank, ADDREV, `PELCR_COLD_SINK=count`, 5529,5 s,
  23,9·10⁹ composizioni, 226 riduzioni di famiglia, memoria circa 2 TB.
- 2026-12-06: 1e7b1ef (`MPI_Improbe` + `MPI_Mrecv`: si riceve il messaggio sondato); 0882246 sink del grafo freddo.
- 2026-11-27: frontend e backend fase 1 (2978254, 712ac7c, 9fe4f7f, 8ed1dbb); `-O2` nei Makefile (1812961);
  funzioni predefinite con arità e tipo nei messaggi (20d88bc); hash della `BookTable` (fc6dcbf).
- 2026-11-26: ADDREV committato (083b586); dd5 con ADDREV completo sul Mac; `make bench` su godel fino a 128 rank.
- 2026-11-25: restrizione dell'ottimizzazione dell'uno (cac504d), EOTADD (329904f), tabella delle costanti che cresce (9ecfd6a).
- 2026-11-17: messaggi lunghi quanto il loro peso (9bfd08a).
- 2026-11-15: pesi come parole di lettere intere (8dec19d), nodi freddi come invariante del passo (5e3df53),
  passata finale lineare (9deb270), `-fires` con più rank (37ce0a8).
- 2026-11-14: `BDump` corretto (d4ab2e1); pulizia del codice (044034e, 1301e27, 6f31423, 8063794).
- 2026-10-30: NDPELCR (algebra Λ*_nd, parser `[t + u]`, read-back con choice) sul branch `non-deterministico`.
- 2026-10-29: creata la cartella `agents/` con `README.md`, `MEMORY.md`, `ROADMAP.md`.
- 2026-10-29: adattatore read-back per le run C in `agents/readback/`, verificato su 167 termini (17 fissi + 150 casuali).
