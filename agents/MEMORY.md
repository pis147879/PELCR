# Memoria di progetto: PELCR

_Ultimo aggiornamento: 2026-12-19_

## Stato al 2026-12-14 (leggere per primo)

I resoconti completi sono nei documenti del progetto claude.ai "PELCR": `claude/ND-PELCR.md` (copia di
`agents/ND-PELCR.md`), `claude/PELCR-prestazioni.md` (prestazioni, memoria, pulizia, stato per data),
`claude/PELCR-frontend-backend.md`, `claude/PELCR-verifica-backend-2026-12-09.md`, `claude/PELCR-dd6-iulia.md`,
`claude/PELCR-vs-HVM.md` (= `agents/hvm/README.md`), `claude/PELCR-dati-distribuiti.md`. Stato e passi aperti in
`ROADMAP.md`.

### Branch (locale = origin, salvo dove detto)

- `addrev-frontend` 5a1a54f: branch di lavoro (frontend/backend, ADDREV, 1e7b1ef, sink del grafo freddo,
  addrev-order). Il branch locale non aveva l'upstream: impostato con `git push -u origin addrev-frontend` (2026-12-19).
- `frontend-backend` 8ed1dbb (senza ADDREV); `non-deterministico` 1812961 (-O2, funzioni predefinite, hash della
  `BookTable`); `addrev` 083b586 (il merge 94737ed con `non-deterministico` c'è solo come `claude/addrev`);
  `booktable-hash` fc6dcbf; `pesi-aritmetici` 37ce0a8; `msgvar` 9bfd08a solo locale.
- I riferimenti `remotes/claude/*` vengono dai bundle del cloud (`Claude outputs/*.bundle`); non c'è un remote
  `claude` configurato. Dal cloud il push è rifiutato: si pusha dal Mac.
- 2026-12-14: `git status` mostra come cancellati molti CSV tracciati sotto `LOGS/` (non per mano degli agenti
  in questa sessione): da chiarire con Marco prima di qualunque commit. Il 2026-12-19 sono ancora 33 CSV, più
  `parser.output` modificato: nei commit aggiungere i file per nome.
- Worktree di questo repo: `../PELCR-addrev` (branch `addrev`, 083b586) e `../PELCR-hash` (`booktable-hash`,
  fc6dcbf), del 2026-11-26; i due commit sono già in `addrev-frontend`. Dalla VM risultano *prunable* solo perché
  i percorsi lì non esistono: mai `git worktree prune` dalla VM.

### Macchine

- Mac `sidechannel.local`: 512 GB, 16 core. godel: 2 × Xeon Gold 6338 (64 core fisici, 128 thread, 2 nodi NUMA),
  256 GB, Open MPI 4.1.6. iulia: 2 × EPYC 7713 (128 core fisici), circa 4 TB, Open MPI 4.1.4. Cloud: 2 core, 8 GB
  (dd5 e oltre non ci stanno).
- iulia, run lunghe a 128 rank: `MPIRUNFLAGS="--bind-to core --map-by core --mca btl_vader_eager_limit 65536
  --mca btl_vader_max_send_size 65536 --mca btl_vader_segment_size 268435456 --mca btl_vader_free_list_max 16384"`
  e `kernel.numa_balancing=0`; per gdb sui rank `sudo sysctl kernel.yama.ptrace_scope=0`.
- godel e Mac oltre i core fisici perdono; a 2 e 4 rank il buffer fisso di `MPI_Bsend` dà `MPI_ERR_BUFFER` su dd5.

### Build ed esecuzione (aggiornamento)

- `-O2` in tutti i Makefile (1812961). Ogni run si lancia dal Makefile:
  `make bench TESTFILE=dd5.plcr NPS="1 2 4" OUTDIR=...`, `make serve NP=8 PORT=7070`,
  `make run|nf FILE=... BACKEND=host:porta`, `make test-nd BACKEND=...`.
- Variabili d'ambiente: `PELCR_REV=1` (ADDREV), `PELCR_REV_CAP` (default REVLETTERS = 8, `h/rev.h`),
  `PELCR_COLD_SINK=count|<dir>`, `PELCR_READBACK_JSON`, `PELCR_FINAL_GML`, `PELCR_DISABLE_STATS_LOGS`.
- MAXLETTERS = 64 (`h/weight.h`, `h/mydefs.h`), MSGLETTERS = 4 (`h/combustion.h`).
- Circa 0,4 s di ogni run sono l'avvio di MPI: sotto 0,5 s le differenze sono rumore.

### Meccanismi introdotti a novembre e dicembre

- 9bfd08a: messaggi lunghi quanto il loro peso. cac504d: niente ottimizzazione dell'uno da una sorgente calda
  verso un nodo freddo. 329904f EOTADD: l'EOT viaggia con l'ultimo arco verso un seminodo.
- 083b586 ADDREV (`rev.c`): un arco unario B (v → n) resta in n con peso 1 e (B, ADDREV) va a v, dove ogni arco A
  dell'altro lato, presente o futuro, diventa BA. Validato a un rank; il crash a più rank in `RevArrive` è corretto
  da `addrev-order.patch` (2026-12-19, sotto).
- Frontend/backend (`channel.c`): il rank 0 del backend fa da gateway TCP; il frontend tiene i nodi freddi; la
  fine di un termine è un invariante dei debiti dei lati, non una quiescenza globale.
- 1e7b1ef: `FunReceiveMessages` riceve il messaggio sondato (`MPI_Improbe` + `MPI_Mrecv`).
- 0882246 `coldsink.c`: gli archi verso nodi freddi contati e scartati, o scritti in file per il read-back.
- 20d88bc: corretto il difetto di `funNarg`/`funType` non inizializzati (funzioni predefinite).

### Decisione: contatori separati delle composizioni (2026-12-19)

Il contatore globale `edge_compositions` non basta per interpretare l'effetto di ADDREV: una catena più o meno
aggregata può cambiare sia le concatenazioni dei pesi sia l'ordine della riduzione distribuita. Va introdotta una
separazione tra composizioni ordinarie, concatenazioni/applicazioni ADDREV e `one_optimizations` (quest'ultimo è già
presente), mantenendo `edge_compositions` come contatore storico compatibile. I contatori vanno azzerati per termine,
scritti nei log/stats e restituiti dal backend persistente, così i confronti tra `PELCR_REV_CAP`, `NP` e run diverse
possono distinguere lavoro di aggregazione, lavoro ordinario e schedulazione.

### 2026-12-19: addrev-order.patch e test in tre classi

- La patch viene da Safe-PELCR (`code/speculative/addrev-order.patch`); committata in 5a1a54f,
  con in più lo stesso intervento in `ThreadInteraction` (`distribution.c`, variante WITHTHREAD, che compila con e
  senza). Causa: con B a peso 1 l'ottimizzazione dell'uno poteva spostare B su un altro rank, e i residui e l'EOT
  di B sorpassavano il messaggio ADDREV (segfault in `RevArrive`, o dd4 con 74 famiglie). Rimedio: campo
  `revkeep` in `struct edge`, messo da `RevFilterAdd` (ora restituisce int) e da `RevArrive` quando inoltra;
  `NodeCombustion` non sposta un arco con `revkeep`.
- Verifiche nel cloud (`OUTPUT/addrev-order-2026-12-19/risultati.txt`): a un rank stessi risultati e famiglie
  (composizioni ±12 sui termini puri; con costanti meno: dcm2005 95.298 → 91.267). Stress dd2succ, 30 run per NP a
  4 e 8 rank con PELCR_REV=1: 0882246 9 crash su 60, la patch 0. dd4 a 2, 4, 8 rank, 10 run: 72 famiglie
  sempre, nessuna differenza misurabile nelle composizioni.
- A un rank PELCR_REV=1 su dd4 fa 934.344 composizioni, a 2–8 rank circa 300.000–370.000 (anche in 0882246).
- `scripts/test_classes.sh`: classi A, B, C (`claude/PELCR-frontend-backend.md`), `compare` fra due cartelle.
  Fatti emersi: il backend (`make serve`) non termina mai, lo script lo ferma; `hot nodes left` e le famiglie
  riportate dal backend contano anche il garbage dei termini precedenti; `brute_force` e `pkzipBrute` vogliono
  `make crypto`; `scan.plcr` ha simboli esterni `X(...)` e il decoder non lo legge; 121triple_f ora gira in
  meno di un secondo (114 s nella batteria di giugno).
- Decoder del read-back nel cloud: `git archive 0f17c0f2 code/ND-VM-PELCR/python
  agents/audits/archive/2026-10-25-review-3.3/review-3.3` del repo `~/marco.live/TEX/2026/ND-PELCRVM2/ND-PELCRVM.github`
  (copia in `OUTPUT/cloud-transfer/ndpelcr-0f17c0f2.tar.gz`), poi `NDPELCR_PYTHON=.../code/ND-VM-PELCR/python`.
- iulia non si raggiunge dalle sessioni di Claude: Remote Control è spento per l'organizzazione e la VM del Mac
  non raggiunge gli host interni. I test su iulia li lancia Marco (ROADMAP, "Test in tre classi").

### Principi di Marco (vincoli di disegno)

- Ogni proprietà, anche globale, è un invariante del passo elementare; niente passate globali (il garbage va
  seguito dinamicamente).
- Nel codice C restano struttura e logica originali; sorgenti il più possibile modulari.
- Per ora niente safe operators in PELCR: solo il lavoro sull'accumulo degli unari.
- Fra due rank i messaggi mantengono l'ordine di invio (serve anche agli EOT).

### Confronti con altre implementazioni (2026-12-12)

- `agents/hvm/README.md`: HVM4, HVM2/Bend sbagliano o vanno in crash sulla famiglia dd (Lamping senza oracolo);
  sul frammento "ammissibile" HVM4 è corretto e molto più veloce. BOHM 1.1 (asperti/BOHM1.1 52d826a) arriva
  solo alla forma normale di testa debole, quindi si usa dd-n I I: stesse famiglie di PELCR, molto meno lavoro
  (safe operators); PELCR supera 5 GB già a dd3 I I.
- Riferimenti: A. Asperti, J. Chroboczek, "Safe Operators: Brackets Closed Forever", Applicable Algebra in
  Engineering, Communication and Computing 8(6):437–468, 1997, doi:10.1007/s002000050083; A. Asperti,
  S. Guerrini, "The Optimal Implementation of Functional Programming Languages", CUP 1998, cap. 9 "Safe Nodes".
  Articolo (PDF) e testo del libro dati in chat il 2026-12-14, non nel repo. Le regole safe: articolo,
  Teorema 27 a pag. 466 (solo in figura); libro, §9.3 Fig. 9.16 e tag al §9.4 (Teorema 9.4.2).

### Safe operators speculativi (bozza di Marco)

- `Ped000628.tex`, "Sharing Graphs, Safe Rules and Directed Virtual Reduction" (dal nome del file, giugno 2000;
  copia in `agents/paper/bozza-Ped000628.tex`, con `agents/paper/note-di-lettura.md`): i safe operators di Asperti–Chroboczek portati su DVR. Regole SR1–SR4
  su cammini di due archi (nomi fusi i.j), tag di safeness, e nelle conclusioni l'idea speculativa. Bozza incompleta (teorema interrotto, regole da ricontrollare).
- Lettura, corrispondenze con ADDREV/EOTADD e punti da verificare: `claude/PELCR-safe-operators-bozza.md`.
- Confronto con le fonti: SR1 e SR2 sono le regole (1) e (2) dell'articolo; SR3 coincide con la regola (3) solo se
  la condizione è h' = h−1 (nella bozza c'è h' = h); SR4 (croissant sotto) non ha corrispondente e ha un buco nella
  dimostrazione.
- Speculativo (definizione di Marco, 2026-12-14): si aggrega una catena di operatori w tenendo memoria delle
  fusioni; a ogni prodotto si controlla se la testa degli esponenziali aggregati ha lift sufficiente per la
  commutazione completa, e se non ce l'ha l'aggregazione si scioglie. Lo scioglimento è locale al passo (nessun
  ritorno indietro nel calcolo) e la correttezza non dipende dalla safeness. Formalizzazione con due soglie B, T
  nella nota del progetto.
- Per ora resta la decisione: niente safe operators nel codice, solo l'accumulo degli unari.
- 2026-12-14: Marco ha fornito le fonti (copie locali ignorate in `agents/paper/supporto/`) e chiesto di partire dalla sezione 3. In `sezione-3.md` prova per lettere esponenziali fuori livello, senza assumere la correttezza globale delle SR.
- 2026-12-15: il progetto del paper prosegue in `~/marco.live/TEX/2026/Safe-PELCR/`. La bozza in `agents/paper/` è un collegamento. Le note qui sono copie storiche.
- 2026-12-14: Marco chiede i safe per PELCR. Priorità a `agents/paper/teorema-26-pelcr.md` (separazione dei nomi in product1). Nota DVR generale accantonata. Cancellazione e certificato locale aperti.
- 2026-12-14: `agents/paper/sr12-locale-pelcr.md`. Cancellazione bilaterale dimostrata in product1. Il bilancio delle lunghezze esclude residui identici per la cancellazione unilaterale riuscita. Aperta la conservazione di Obs con residui diversi.
- 2026-12-14: Marco vuole una nuova versione del paper dalla bozza, scritta da un agente; le indicazioni sono nella
  ROADMAP ("Paper sui safe operators in DVR"). Articolo e libro di Asperti non vanno nel repo.
- 2026-12-14, ADDREV senza limite (cloud): composizioni quasi uguali al limite 8 (dd4 927.612 contro 934.332,
  dd2 I I 757 contro 933, dd3 I I uguale e sempre oltre 5 GB). L'aggregazione speculativa, che è senza perdita, non
  cambierebbe l'ordine dei passi. Su dd3 I I le 39 famiglie finiscono prima di 100.000 composizioni, poi il grafo
  cresce di circa 0,6 nodi per composizione. Dettagli in `OUTPUT/addrev-nocap-2026-12-14/risultati.txt`.
- 2026-12-14, test delle regole della bozza (copia nel cloud, `OUTPUT/safe-rules-2026-12-14/`): senza ADDREV ogni
  peso residuo ha al più una lettera w, quindi le regole sulle parole non scattano mai; con ADDREV, senza tag i
  risultati sono sbagliati (dd2 su succ/0 dà 2 invece di 256), con il tag (conservativo, o "duplicato da un
  contro-arco che comincia con p/q") sono giusti ma le cancellazioni sono 0. Il tag fedele in DVR resta da trovare.
- 2026-12-14, SR solo nei punti d'incontro di ADDREV (`WeightConcat(B, A)`), idea di Marco: senza tag dd2 su
  succ/0 dà 2. Marcando invece di cancellare, la lettera di sotto di ogni sequenza cancellabile viene sempre
  annichilata più avanti dal suo duale (mai uno zero): il nome dell'unario non conta, ma la sua presenza sì;
  non è safe nel senso di Asperti. Patch con `PELCR_SAFE=1|2|3|4` in `OUTPUT/safe-rules-2026-12-14/`.
- Build con `MAXLETTERS` grande (es. 2046): va lanciata con `ulimit -s unlimited`, perché `product1`
  (`symbolic.c`) è ricorsivo con buffer da MAXLETTERS lettere per chiamata; il limite di ADDREV resta
  MAXLETTERS/2.
- Per i test nel cloud: `git archive HEAD` sul Mac in `OUTPUT/cloud-transfer/`, poi apt `flex bison
  libopenmpi-dev openmpi-bin`, `Makefile.head -> Makefile.linux`; il binario va lanciato dalla radice del repo
  (scrive in `LOGS/`, altrimenti segfault in `BuildApplication`).

## Repository

- Branch principale: `master` (`origin/HEAD -> origin/master`).
- Branch di lavoro al 2026-10-29: `codex/no-ffi-min-memory`, allineato con origin (HEAD `3546c3a`).
- 2026-10-30: commit `9fed48c` su `codex/no-ffi-min-memory` (agents/ e Claude outputs/, prima non versionati),
  poi branch `non-deterministico` per NDPELCR (choice non deterministica): vedi `agents/ND-PELCR.md`.
- Worktree segnati *prunable* in `/private/tmp`: `cianf-benchmarking`, `cleaned-up-version`, una baseline in detached HEAD.
- I report `PERFORMANCE_DD4_REPORT.md`, `PERFORMANCE_DD4_IULIA_REPORT.md`, `PERFORMANCE_DD5_IULIA_REPORT.md`
  esistono solo sui branch `codex/free-booktable-memory`, `codex/restore-hot-cold-graph`, `comment-fra-hot-stats`.

## Build ed esecuzione

- `Makefile` include `Makefile.head` (symlink a `Makefile.mac`); varianti: `Makefile.linux`, `Makefile.iulia`, `Makefile.docker`.
- Compilazione con `mpicc` (MPI); parser con `flex` (`les.fl`) e `bison` (`parser.y`).
- Eseguibile: `build/combustion.mac` (variabile `EXECS`).
- Mac (2026-11-13): `Makefile.mac` usa l'Open MPI di `/opt/homebrew` (Apple Silicon, build arm64) se c'è
  `/opt/homebrew/bin/mpicc`, altrimenti `/usr/local` con `-arch x86_64` (Homebrew Intel, Rosetta; su macOS Tahoe non
  piu' supportato, PMIx rotto). `Makefile.linux` sceglie `/usr/lib64/openmpi` o `/usr` e `flex`. Un errore di
  compilazione ora ferma la build (prima `|| true` faceva linkare oggetti vecchi): `make` basta.
- Esecuzione senza Python: `make run FILE=nd/two-ab.plcr` o `make run EXPR='(\f.\x.(f)(f)x)[a + b]'` (`FIRES=N`, `NP=N`):
  grafo finale in `OUTPUT/run/<nome>.{json,gml,log}`, statistiche e tempo trascorso; `make nf ...` aggiunge il read-back
  (Python). `make check-parallel NP=16 TESTFILE=dd4.plcr`: tempi 1 rank / NP rank, speedup ed efficienza.
- `BDump` (combustion.c) scorreva tutta la coda dei messaggi a ogni messaggio anche senza traccia: costo per messaggio
  proporzionale alla coda, quindi speedup paralleli superlineari fittizi (dd4: 174 s su 1 rank, 73x con 32 rank).
  Corretto il 2026-11-13: dd4 su 1 rank 5,4 s nel cloud, stesse statistiche.
- Esecuzione tipo (dal Makefile):
  `printf '#setdir "pelcrexamples" ; #open "dd3.plcr"\n' | mpirun -np N build/combustion.mac -- -loop 10000000`
- Opzioni in `main.c`: `-v`, `-t`, `-I <file>`, `-loop N`, `-fires N`, `-prnstep N`, `-o <outfile>`, `--no-dump-output` / `-qdump`.
- `make GMP=1` per valori utente a precisione arbitraria; `MAXPENDING=…` opzionale.

## Linguaggio .plcr

- Esempi in `pelcrexamples/`.
- Direttive riconosciute dal lexer: `#def`, `#open`/`#load`, `#setdir`, `#gml`, `#write`, `#trace`, `#verbose`, `#status`, `#symbol`, `#setloops`, `#setfires`, `#quit`, ...
- `dd2.plcr` è `(delta)(delta)two` con `delta = \x.(x)x` e `two` numerale di Church 2; la forma normale è il numerale di Church 256.

## Output dei grafi

- Formato GML, scritto da `print.c` in file `<outfile><rank>.<loops>.<sq>.gml` (grafo hot e cold, archi con etichette di peso come `++-w(0,0)q`).
- `pelcrexamples/dd4.gml` è un esempio statico prodotto da `lambda2gml`.
- Ignorati da git: `GML/`, `LOGS/`, `REPORTS/`, `OUTPUT/`, `build/`, `*.gml`, `*.log`, `*.dat`.

## Vincoli e decisioni

- 2026-10-29: per ora non modificare i sorgenti.
- 2026-10-30: su richiesta di Marco, sul branch `non-deterministico` sono stati modificati algebra dinamica
  (`symbolic.c`), parser (`parser.y`, `buildgraph.c`) e read-back (`read_back.c`, `agents/readback/`)
  secondo l'articolo ND-PELCR; altrove la regola resta: niente modifiche ai sorgenti senza consenso.
- 2026-10-29: creata la cartella `agents/`; prima non esistevano file per agenti.

## Build verificata (2026-10-29)

- La VM Linux collegata alla cartella non ha `mpicc`, `flex`, `bison` e non può installarli (apt bloccato, niente sudo).
- Build riuscita nel workspace cloud (Ubuntu 24.04, x86_64) su una copia dei sorgenti, senza modificarli:
  `apt-get install flex libopenmpi-dev openmpi-bin`, `Makefile.head -> Makefile.linux`,
  `make gcombustion shared MPIR_HOME=/usr LEX=flex` -> `build/combustion.linux` (11 warning innocui).
- Run: `printf '#setdir "pelcrexamples" ; #open "dd2.plcr"\n' | mpirun -np 1 build/combustion.linux -- -loop 10000000`
  (da root servono `OMPI_ALLOW_RUN_AS_ROOT=1 OMPI_ALLOW_RUN_AS_ROOT_CONFIRM=1`).
- dd2 su 1 rank: ~0,4 s, 88 nodi finali (tutti cold), 482 edge compositions, 241 fires, 14 family reductions.
  Senza `#gml`/`#write`/`-o` non scrive GML.

## NDPELCR (branch `non-deterministico`, 2026-10-30)

- Sintassi `[t + u]`; pesi in Λ*_nd scritti `u1|u0` (o `u1` per (erase(u1), u1)); generatori di choice
  `c(2i,1)`/`c(2i+1,1)` solo nella componente 0; dettagli e verifiche in `agents/ND-PELCR.md`.
- `-readback <file>`: `read_back.c` scrive il grafo finale in JSON (anche variabili libere); niente più gdb.
- Pesi: parole di lettere intere (`h/weight.h`, branch `pesi-aritmetici`), al più `MAXLETTERS` lettere
  (16 fino a ADDREV, ora 64; override `make MAXLETTERS=...`); a fine run `max weight length` = lettere del peso più lungo.
- Nodi caldi e freddi (regole di Marco, 2026-11-15): un arco che punta a un nodo freddo è freddo e la sua
  sorgente è fredda (`AddEdge`; sorgente su un altro rank: messaggio `COLD_TAG`, `SendColdNotice`); una
  composizione con un arco di sorgente fredda crea un nodo freddo; un arco con sorgente fredda si ottimizza
  (one-optimization) come gli altri; nel grafo iniziale la sorgente dell'arco della porta è fredda prima che
  i suoi archi partano (`MarkColdNodes`). Freddo = non verrà mai consumato: a fine run completa tutti i nodi
  sono già freddi e nessuno ha entrambi gli EOT; un nodo freddo non viene mai rimosso (`SinkRemove`).
- Test: `python3 agents/readback/test_c_readback.py --random 200 --seed 7` (serve `NDPELCR_PYTHON`);
  confronto con il prototipo Wolfram: `agents/readback/compare_wolfram.py` (wolframscript o Mathics 3).

## Read-back

- Fino al 2026-10-29 in PELCR (C) il read-back non era implementato: `read_back.c` stampava solo l'indirizzo
  della porta principale (ora scrive il dump con `-readback`, vedi sopra).
- Implementazione esistente (articolo ND-PELCR): `~/marco.live/TEX/2026/ND-PELCRVM2/ND-PELCRVM.github/code/ND-VM-PELCR/python/pelcr_readback.py`
  (VM Python con choice; decoder a token su Obs = EX; usa `agents/review-3.3` via `_paths.py`).
  Uso: `python3 -B pelcr_readback.py --timeout=150 --steps=10000000 '<termine>'`.
- Sintassi dei termini come in PELCR: `(f)(f)x = (f)((f)x)`, quindi `(delta)(delta)two = δ(δ 2)`.
- Verifica 2026-10-29 con la VM Python: `(δ)two` -> λf.λx.f⁴x (482 passi);
  `(δ)(δ)two` -> λf.λx.f²⁵⁶x (92490 passi, 20 cammini osservati, ~81 s).
  Questo verifica il termine; per l'output della run C vedi sotto.

## Adattatore read-back per PELCR (C) (2026-10-29)

- In `agents/readback/` (vedi README lì): gdb legge il grafo finale a `read_back` (`pelcr_gdb_dump.py`),
  `pelcr_c_readback.py` lo traduce nel dump del modello Python di ND-PELCR e chiama il decoder;
  `pelcr_run.py` fa tutto per un termine o un `.plcr`; `test_c_readback.py` confronta con nf(t).
- La stampa finale `Print(G, incoming, 1000000)` è commentata in `combustion.c`; il GML di `Print`
  non riporta il lato della sorgente degli archi (`e->side`), quindi non basta per il read-back.
- Convenzioni C -> ND: `p` e `q` scambiati; `!k` solleva tutto ciò che segue; componente 0 = parola senza p, q;
  la sorgente di un arco è (creator, chiave): creator = size per le chiavi del costruttore, risolte da `BookTable[size]`.
- `SinkRemove` libera i nodi ma lascia le voci nella book table (`FREE_HOT_BOOKTABLE_ENTRIES` = 0):
  con indirizzi riusati i nomi si confondono, perciò la run va fatta con `free()` disattivata (`nofree.c`, LD_PRELOAD).
- Verifica: dd2 -> λf.λx.f²⁵⁶x (88 nodi, 97 archi, 20 cammini; read-back ~20-27 s);
  17 termini fissi + 150 casuali chiusi tutti uguali a nf(t).
- Limiti: termini chiusi, niente `X(...)`, un solo rank, gdb (Linux). JSON di dd2 in `OUTPUT/readback/dd2.json`.

## Grafi intermedi in GML (2026-10-29)

- PELCR scrive snapshot GML solo in modalità trace: `#write "<prefisso>" ; #trace ;` prima di `#open`.
  `Print` viene chiamata a ogni one-optimization; file `<prefisso><rank %5d><loops %5d><composizioni %3d>.gml`
  (nomi con spazi). Per dd2: 92 snapshot, composizioni 2…481 su 482; la run in trace dà le stesse statistiche.
- Colori di `Print`: archi rossi `#aa0000` = lato LEFT del nodo, blu `#0000aa` = RIGHT, verdi = messaggi
  ancora nel buffer `incoming`; nodi gialli `#FFFF0F` = senza archi, `#AAAA00` = con archi.
- Il GML grezzo di `Print` non si apre nei programmi GML: id dei nodi = indirizzi (> 2^31) e etichetta del grafo su più righe.
  `agents/gml/clean_gml.py` rinumera i nodi 0..n-1 (indirizzo come label), mette l'etichetta su una riga e dà un id agli archi:
  il risultato `*.clean.gml` si apre con networkx e igraph.
- Marco usa yEd: `agents/gml/gml_to_yed.py` converte il GML di PELCR in GraphML yEd (colori di `Print`,
  pesi come etichette degli archi, layout dall'alto in basso calcolato con Graphviz `dot`).
- dd2 a metà esecuzione: `GML/dd2_mid_245of482.gml` (grezzo) `GML/dd2_mid_245of482.clean.gml` e `GML/dd2_mid_245of482.graphml` (61 nodi, 69 archi, di cui 26 messaggi in attesa).
- dd3 dopo pochi passi: `#setfires 800` con trace dà 110 snapshot; `GML/dd3_early_380.*` (380 composizioni, 112 nodi, 130 archi).
  La run limitata si ferma a 813 composizioni (298 nodi).

## Sfondo per il sito (2026-10-29)

- `agents/gml/gml_to_background.py`: GML di PELCR -> SVG (layout Graphviz neato, archi come spline, nodi al centro degli archi,
  layout stirato a 16:9, sfondo trasparente; `--theme light|dark|pelcr`, `--labels`, `--keep-ratio`).
  `agents/gml/svg2png.py` rende l'SVG in PNG con Chromium (playwright: solo nel cloud).
- Prodotti in `OUTPUT/website/`: `dd2-sfondo-{chiaro,scuro,pelcr}.svg` e `-2560x1440.png`, `anteprima.png`.
- dd3 a ~500 nodi: con `#setfires 1600` (trace) la run fa 1854 composizioni, 240 snapshot; i nodi saltano da 460
  (composizione 1381) a 518 (1478). `GML/dd3_1478_518nodi.{gml,clean.gml,graphml}` (518 nodi, 591 archi).
- Su ~500 nodi il routing delle spline di Graphviz non finisce in 100 s: `gml_to_background.py --splines auto`
  le usa fino a 150 nodi, poi archi dritti; `gml_to_yed.py` prende solo le posizioni (`splines=false`).
  Le etichette dei pesi su 500 nodi si sovrappongono: sfondi dd3 senza `--labels`, con `--drop-isolated`.
- Sfondi dd3: `OUTPUT/website/dd3-518nodi-sfondo-{chiaro,scuro,pelcr}.svg` (~80 KB) e `-2560x1440.png`, `anteprima-dd3-518nodi.png`.
- dd3 a ~1000 nodi: `#setfires 4000` (trace) -> 4216 composizioni, 342 snapshot (54 MB), 1931 nodi a fine run;
  scelto 2423 composizioni: 1001 nodi (996 con archi), 1163 archi. `GML/dd3_2423_1001nodi.{gml,clean.gml,graphml}`,
  sfondi `OUTPUT/website/dd3-1001nodi-sfondo-{chiaro,scuro,pelcr}.svg` (~160 KB) e `-2560x1440.png`.
- dd3 a ~2000 nodi: `#setfires 6000` (trace) -> 361 snapshot (64 MB), l'ultimo a 5753 composizioni con 2801 nodi;
  scelto 4418 composizioni: 2041 nodi (2013 con archi), 2176 archi. `GML/dd3_4418_2041nodi.{gml,clean.gml,graphml}`,
  sfondi `OUTPUT/website/dd3-2041nodi-sfondo-*` (~300 KB SVG). `gml_to_background.py` ora assottiglia tratti e punti
  sui grafi densi (fattore (300/n)^0.25, minimo 0.6).

## Snapshot a un momento preciso (2026-10-29)

- Metodo migliore della modalità trace: gdb ferma PELCR al primo `NodeCombustion` con `graph_nodes >= N`
  (o `edge_compositions >= N`, o a `read_back`) e chiama la `Print` di PELCR; nessuno snapshot intermedio.
  Script: `agents/gml/pelcr_snapshot.sh <file.plcr> nodes|compositions|end [N]` (Linux, gdb).
- dd3 completo: 13439 composizioni, ~1 s, grafo finale 7138 nodi e 7301 archi: dd3 non arriva a 10000 nodi.
  `GML/dd3_finale_13439_7138nodi.{gml,clean.gml,graphml}`.
- dd4 ((δ)(δ)4) a 10000 nodi: 16979 composizioni, 11002 archi. `GML/dd4_16979_10000nodi.{gml,clean.gml,graphml}` (graphml 11,6 MB).
  Sfondi `OUTPUT/website/dd4-10000nodi-sfondo-*`: SVG 1,5 MB (300 KB gzip), PNG ~2,6 MB, WebP ~0,7 MB.
- Oltre 3000 nodi: neato non finisce in 5 minuti; `gml_to_background.py` e `gml_to_yed.py` usano `sfdp`.
  Punti e tratti si riducono con la densità (tratto ~0,4 e punti ~0,23 a 10000 nodi).
- dd4 a ~20000 nodi: `pelcr_snapshot.sh pelcrexamples/dd4.plcr nodes 20000` -> 32294 composizioni, 20197 nodi, 22133 archi
  (~18 s). `GML/dd4_32294_20197nodi.{gml,graphml}` (graphml 23 MB, conversione ~100 s sul Mac); sfondi
  `OUTPUT/website/dd4-20000nodi-sfondo-*` (SVG 3,1 MB, WebP ~0,8-1,1 MB).
- BUG (non corretto, sorgenti intatti): `write_buffer` in `print.c` avanza con `% MAXPENDING` (520000) mentre dal commit
  "Use elastic pending buffers" il buffer `incoming` è circolare su `capacity` (es. 8192). Con il buffer "avvolto"
  (first > last) `Print` legge oltre il buffer e va in segfault in `table_iget` (table = NULL): visto su dd4 a 20000 nodi
  (first 7803, last 2920, capacity 8192). `BDump` invece usa già `% b->capacity`. Correzione probabile: `% b->capacity`
  alla riga 302 di print.c (2026-12-14: ancora presente, riga 305). Aggirato in `pelcr_snapshot.sh` con la condizione `incoming[0].first <= incoming[0].last`.
- Marco lavora i grafi in yEd e salva in `GML/` (es. `dd3-2423.pdf`, `dd4-16979.pdf`, `.graphml`/`.clean.gml` risalvati da yEd):
  non sovrascrivere file in `GML/` già esistenti, usare nomi nuovi.
- dd5 ((δ)(δ)5) a ~30000 nodi: `pelcr_snapshot.sh pelcrexamples/dd5.plcr nodes 30000` -> 46874 composizioni,
  30424 nodi, 32949 archi (~29 s). `GML/dd5_46874_30424nodi.gml` e `.graphmlz` (GraphML compresso, 1 MB:
  il .graphml da 35 MB supera il limite di trasferimento). Sfondi `OUTPUT/website/dd5-30000nodi-sfondo-*`
  (SVG 4,6 MB, WebP 1,1-1,4 MB). `gml_to_yed.py` sopra 3000 nodi calcola il layout senza etichette (30000 nodi: 13 s).
