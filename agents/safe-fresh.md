# Safe con generatori fresh in PELCR

Ramo `safe-fresh` (da `addrev-frontend` a 0548608). Passo 1 del piano approvato da Marco il 2027-01-01:
definizione formale del peso safe e del generatore fresh. Il documento riprende, per il PELCR di oggi
(catene `L_RUN`, forma a token, hold), il lavoro di Safe-PELCR:

- il paper, sezioni "Safe Rules", "Safeness and speculative evaluation" e "When an operator can be removed";
- `agents/sezione-3.md` e `agents/speculativo.md` (soglie B, T e spostamento D);
- `agents/teorema-26-pelcr.md` (separazione dei nomi);
- `agents/fusioni.md` e `code/speculative/fusion.patch`, quarta versione: lettera fusa, tabella delle voci,
  commutazione in blocco, annichilazione delle copie, scioglimento, rifusione all'arrivo.

Rispetto a quei testi ci sono due aggiunte:

- il criterio safe per una corsa di qualsiasi lunghezza ($T=B$, sezione 3), controllato sul peso ricomposto e
  non sui frammenti;
- la misura che rende verificabile, termine per termine, l'obbligo di prova del generatore chiuso per sempre
  (le annichilazioni miste, sezione 5).

## 1. Parole e prodotto

**Lettere e parole.** Una lettera è $!^n x$: $n$ è il livello, $x$ un generatore.

- Il lift di $w_{i,h}$ è $h$; $p$ e $q$ hanno lift 1 nelle commutazioni di PELCR (rami 50 e 51 di
  `product_core`). La bozza usa invece lift 0.
- Un peso classico è una parola positiva in forma canonica, con i livelli non decrescenti (`canon_word`).
- Il prodotto lavora sulla forma a token, in cui $!g$ alza di $g$ il livello di ciò che segue, e calcola
  $a^*b=b_1a_1^*$ oppure 0.

**Corsa.** Una corsa è una sequenza massimale $X=x_1\cdots x_r$, con $r\ge2$, di lettere $w$ consecutive in una
parola canonica. La testa di una catena `L_RUN` non ne fa parte: una catena interrompe la corsa, perché le catene
di una stessa $w$ ripetuta restano `L_RUN` (decisione di Marco del 2026-12-28). Indichiamo con $n_t$ i livelli
relativi alla prima lettera ($n_1=0$, non decrescenti) e con $h_t$ i lift.

## 2. Riassunto di una corsa

$$D_0=0,\qquad D_t=D_{t-1}+h_t-1,\qquad D=D_r,\qquad \mathit{span}=n_r,$$
$$B=\min_t n_t=0,\qquad T=\max_t\,(n_t-D_{t-1})\ \ge 0 .$$

**Lemma 1 (commutazione in blocco; paper, "Keeping the components of a path").** Una lettera di livello
relativo $m$ e lift $f$ incontra $X$ nell'ordine del prodotto.

- Supera tutte le componenti da sopra se e solo se $m>T$, ed esce al livello $m+D$; $X$ resta invariata.
- Passa sotto tutte le componenti se e solo se $m<B$; allora $X$ si trasla di $f-1$ e la lettera esce invariata.
- Negli altri casi almeno un confronto richiede i nomi, oppure gli attraversamenti sono misti.

Per una concatenazione $UV$ nell'ordine dato valgono
$D=D_U+D_V$, $B=\min(B_U,B_V)$ e $T=\max(T_U,\,T_V-D_U)$, con i livelli di $V$ espressi nella scala di $U$.
Se `canon_word` riordina le lettere, il riassunto si ricalcola sulla sequenza effettiva.

## 3. Peso safe e generatore fresh

**Definizione 1 (corsa safe).** $X$ è safe se $T=B$, cioè se $n_t\le D_{t-1}$ per ogni $t$.

**Proposizione 1.** $X$ è safe se e solo se ogni lettera $\gamma=!^m w_{s,f}$ con $m\ne n_1$ attraversa $X$ in
modo uniforme, tutta da sopra o tutta da sotto. In quel caso $X$ agisce sulle lettere come un solo generatore di
lift $H=D+1$ al livello $n_1$:

- da sopra esce al livello $m+H-1$;
- da sotto trasla il generatore di $f-1$.

*Dimostrazione.* Per il Lemma 1 l'attraversamento è uniforme esattamente quando $m>T$ oppure $m<B$.

- Se $T=B=n_1$, ogni $m\ne n_1$ soddisfa una delle due condizioni.
- Se $T>B$, la lettera di livello $m=T\ne n_1$ non ne soddisfa nessuna.
- Le uscite sono quelle del Lemma 1, con $D=H-1$. ∎

La Proposizione 1 estende a corse di qualsiasi lunghezza la Proposizione "uniform" del paper, che tratta una
coppia: per $r=2$ la condizione $T=B$ è $0\le d\le h_1-1$, con $d=n_2-n_1$. Ne seguono i casi del paper:

| | parametri | $T$ | safe |
|---|---|---|---|
| SR1, SR2 | $h=2$, $k=0$, $d\in\{1,0\}$ | $n$ | sì, $H=1$ |
| SR3 | $h\ge1$, $k>0$, $d=h-1$ | $n$ | sì, $H=h+k-1$ |
| SR3 della bozza | $d=h$ | $n+1$ | no |
| SR4 | $h=0$, $d=-1$ | $n$, con $B=n-1$ | no (e $d<0$ non è canonico) |

**Sull'intero peso, non sui frammenti.** La condizione riguarda la sequenza ricomposta.

- Due frammenti safe possono dare un tutto non safe: $UV$ è safe se e solo se $B_V\le B_U+D_U$.
- Un frammento non safe può stare dentro un tutto safe. Esempio, con i livelli assoluti:
  - $U=w_{1,5}$ a 0, quindi $D_U=4$;
  - $V=w_{2,1}$ a 0 e $w_{3,1}$ a 3, quindi $T_V=3>0$: $V$ da sola non è safe;
  - per $UV$ (livelli 0, 0, 3) vale $T=\max(0,\,0-4,\,3-4)=0=B$: il tutto è safe.
- Il controllo fatto coppia per coppia, con la condizione del paper fra lettere vicine, è più restrittivo: nel
  secondo esempio la coppia $w_{2,1},w_{3,1}$ non lo passa.

**Definizione 2 (generatore fresh).** Una corsa $X$ si rappresenta con una lettera fusa $F=[e]_{n}$.

- **Voce.** $e$ è una voce immutabile della tabella delle fusioni: le lettere di $X$ con i livelli relativi e il
  riassunto $(\mathit{span},D,T)$.
- **Livello.** $n$ è il livello della prima lettera.
- **Nome e lift.** Il nome di $F$ è la voce; il suo lift è $H=D+1$.
- **Condivisione.** Le voci uguali a meno di traslazione sono la stessa voce (hash sul contenuto relativo). Due
  copie della stessa corsa hanno quindi lo stesso nome, in qualunque nodo o rank siano state fuse.
- **Fresh o speculativa.** $F$ è un *generatore fresh* se $X$ è safe; altrimenti è una *lettera fusa speculativa*,
  che si riapre nella banda $B\le m\le T$.

## 4. Prodotto con lettere fuse (regole esatte)

Nella forma a token, dopo $F$ il livello corrente avanza di $\mathit{span}$.

- **R1, sopra.** $F$ è in testa e l'altra parola comincia con $!g$, $g>T$. Un passo: $F$ resta sul suo lato,
  l'incremento opposto diventa $g+D-\mathit{span}$ e davanti al risultato opposto va $!\mathit{span}$.
- **R2, sotto.** Una lettera che passa sotto $F$ incontra il $!g$ che precede $F$, e la regola classica della
  commutazione lo trasforma in $!(g+f-1)$. $F$ si trasla in un passo e non serve una regola nuova.
- **R3, copie.** $F$ contro $F$, stessa voce e stesso livello. Un passo: annichilazione, con $!\mathit{span}$
  davanti a entrambi i risultati.
- **R3′, prefisso** (2027-01-01, sera). $F$ contro $G$ allo stesso livello, con la corsa di $F$ prefisso proprio di
  quella di $G$ (le stesse lettere agli stessi livelli relativi), o viceversa. Un passo: il prefisso comune si
  annichila, davanti a entrambi i risultati va $!\mathit{span}_F$ e dal lato di $G$ resta il suo suffisso: l'incremento
  fino alla prima lettera non comune e il resto (ancora fuso se ha almeno due lettere).
- **R3″, la stessa corsa scritta per intero.** $F$ contro una parola che comincia con lettere $w$ semplici: se le
  lettere di $F$ e i token dell'altra parola coincidono (gli stessi incrementi e le stesse $w$) per tutta la corsa, o
  per tutto il resto dell'altra parola, la parte comune si annichila in un passo. È il caso di una copia della corsa
  che non è passata da `WeightConcat` (un residuo, o una corsa sciolta). R3′ e R3″ insieme dicono che il nome di una
  corsa è il suo contenuto, in qualunque rappresentazione.
- **R4, scioglimento.** In ogni altro caso con $F$ in testa, $F$ diventa $x_1$, l'incremento fino a $x_2$ e il
  resto della corsa (ancora fuso se ha almeno due lettere); poi si prosegue con le regole classiche.
- **Lettere esterne o choice.** Con lettere esterne (`L_X`) o choice nelle parole si applica sempre R4. Così i
  contatori di riferimento delle costanti esterne si aggiornano lettera per lettera, come nel prodotto classico.

**Teorema 1 (esattezza).** Siano $a,b$ parole a token con lettere fuse e $\hat a,\hat b$ le loro espansioni.
Il prodotto con R1-R4 e `product1` su $\hat a,\hat b$ hanno:

- lo stesso esito;
- lo stesso conteggio delle riduzioni di famiglia;
- residui uguali dopo l'espansione.

*Dimostrazione.* Per induzione sulla ricorsione del prodotto.

- R1 è il Lemma 1 da sopra, più la contabilità dei token.
- R2 è la regola classica.
- R3 è $(Pu)^*(Pv)=u^*v$ per $P^*P=1$, con gli incrementi comuni ripristinati come nel ramo classico dei due bang
  uguali. Le annichilazioni di $w$ non contano come riduzioni di famiglia: contano solo quelle di $p$ e $q$.
- R3′ è la stessa identità con $P$ la corsa di $F$ e $v$ il suffisso di $G$ seguito dal resto della parola; R3″ la
  stessa, con $P$ scritta per intero da un lato.
- R4 è la definizione dell'espansione. ∎

Verifica in Safe-PELCR (`fused_differential.py`, quarta versione): 0 differenze su 300.000 coppie di parole casuali
fino a 20 lettere e su 100.000 fino a 120. Va rifatta sul porting (sezione 8).

**Corollario 1.** Se il limite di ADDREV si conta sul peso espanso (con le catene che un prodotto ne farebbe), la
macchina con le lettere fuse fa le stesse esecuzioni della macchina senza fusione, a parità di scelte di
scheduling. "Le stesse esecuzioni" vuol dire stesse composizioni, fires, ottimizzazioni dell'uno, famiglie e
grafo finale dopo l'espansione. Cambia solo il costo di ogni passo. Fa eccezione solo il caso in cui l'originale
si ferma per un peso troppo lungo: la versione fusa controlla la lunghezza del peso fuso e prosegue. Safe-PELCR ha
già confrontato 28 configurazioni con l'originale.

**Trasporto.** Il 99,3 % delle composizioni di dd3 I I sono trasporti (MEMORY, 2026-12-30). Per il Lemma
"Transport" del paper, se $B_X>T_Y$ allora $X^*Y=Y(\tau_{D(Y)}X)^*$. Con le lettere fuse:

- $\tau$ su una lettera fusa cambia solo il suo livello;
- $Y$ fusa si attraversa con R1.

Un trasporto costa quindi O(1) lettere invece di $O(|X|+|Y|)$. È il "trasportare una parola lunga costa come una
lettera" misurato in Safe-PELCR.

**Ordine delle annichilazioni.** R3 toglie la corsa intera in un passo. Il prodotto classico annichila le stesse
lettere nello stesso ordine, dentro un solo prodotto, senza stati intermedi osservati da una combustione: il
risultato e le decisioni della macchina non cambiano.

## 5. Il generatore chiuso per sempre e l'obbligo di prova

La semantica di BOHM ("brackets closed forever") tratta $F$ safe come un generatore vero anche al suo livello.

**R4′.** Al livello $n_1$, contro una lettera che non è una copia di $F$ (cioè non è una lettera fusa della stessa
voce), il risultato è 0, senza scioglimento.

Contro $p$, $q$ o una $w$ di nome diverso da quello di $x_1$ anche il prodotto classico dà 0. R4′ differisce da R4
in un solo caso: una lettera con il nome di $x_1$ che non è la prima lettera di una copia della stessa corsa (una
$w$ libera, la testa di una catena, la prima lettera di un'altra voce). Lì il prodotto classico annichila $x_1$ e
prosegue, mentre R4′ dà 0. È un'*annichilazione mista*: fra una lettera di una corsa fusa safe e una lettera che
non è la lettera corrispondente di una copia della stessa voce.

**Proposizione 2** (dalla separazione dei nomi, `teorema-26-pelcr.md`). Si sostituisca R4 con R4′ per le lettere
fuse safe. La traccia dei prodotti (esiti e residui a meno del nome) si conserva se e solo se, nell'esecuzione
esatta, nessun prodotto riuscito contiene un'annichilazione mista.

*Dimostrazione (schema).* R4′ equivale a dare a $F$ un nome fresco: le lettere della corsa fusa sono le lettere
marcate della proposizione di separazione, e le loro copie, fuse nella stessa voce, si annichilano fra loro con R3.
Fino al primo prodotto riuscito con un'annichilazione mista le due esecuzioni fanno gli stessi passi, perché R1,
R2 e R3 non leggono nomi diversi dalla voce. In quel prodotto R4′ dà 0 dove il prodotto esatto riesce. ∎

Il confronto vale a parità di scheduling; per un'esecuzione non terminata si ragiona sui suoi prefissi finiti,
come nella proposizione di separazione.

**Conseguenza pratica.** La versione esatta conta le annichilazioni miste (contatore `mixed`). Se su un termine
il contatore vale 0, la versione chiusa per sempre avrebbe dato la stessa esecuzione. L'obbligo di prova, la
safeness alla Asperti-Chroboczek tradotta in DVR, diventa così una misura per termine prima che una dimostrazione.

**Con R3′, R3″ e con le corse safe atomiche** (misure del 2027-01-01, MEMORY). Senza R3′ le annichilazioni miste di
dd2 I I, 2 2 2 2 I I e dd3 I I erano tutte di un tipo: una corsa safe contro una sua copia allungata da ADDREV. R3′ le
annichila in un passo (è esatta) e il contatore va a 0; con le corse safe atomiche (`PELCR_SAFE=2`, sezione 7) la copia
allungata conserva il nome e l'incontro è un R3. Su quei termini R4′ fa allora la stessa esecuzione della versione
esatta. Su `dd2succ` e su un termine casuale del test del read-back (rand51) restavano annichilazioni miste (12 e 4) di
un secondo tipo: la corsa fusa da un lato e le stesse lettere non fuse dall'altro. Lì R4′ sbagliava davvero (dd2succ dà
1 invece di 256, rand51 un grafo finale senza read-back), come la Proposizione 2 prevede. R3″ le annichila (è esatta) e
il contatore va a 0; con R3″ anche R4′ dà i risultati giusti. La Proposizione 2 funziona da predittore in entrambe le
direzioni.

**Oltre: togliere la corsa.** Rappresentare con 1 le corse safe di lift $H=1$ (SR1 e SR2 come fili) attiverebbe il
test dell'uno e l'ottimizzazione dell'uno, e quindi toglierebbe composizioni come in BOHM. Non è però
un'identità di $\Lambda^*$: al livello $n$, con un nome diverso, $P^*\gamma=0$ mentre $1^*\gamma=\gamma$. Inoltre
la Congettura R, nella forma senza restrizioni, è confutata nel paper.

**Proposizione 3 (cancellazione).** Si sostituisca con 1, quando nasce, ogni corsa safe di lift 1. Perché
l'esecuzione resti quella della semantica chiusa servono due cose:

- nessun prodotto deve interrogare una di quelle corse al suo livello con una lettera che non è una sua copia
  (con R4′ quel prodotto dà 0, con il filo passerebbe);
- le copie della corsa che la incontrano devono essere cancellate anch'esse, altrimenti resta da un lato sola la
  metà di un'annichilazione (la restrizione sulla cancellazione da un lato sola, nel paper).

La prima condizione si misura: è il contatore "zeros of closed runs (… of lift 1)" della semantica chiusa. La
cancellazione fatta solo con il criterio locale $T=B$ (`PELCR_SAFE_ERASE`, 2027-01-01) non è corretta sui termini di
prova:

- su dd2 I I e 2 2 2 2 I I `PELCR_SAFE_CHECK` trova prodotti che danno 0 dove il prodotto classico riesce;
- su 2 2 2 I I il grafo finale non si legge (ciclo nel dump) e le composizioni salgono da 430 a 498;
- il contatore vale 11 su dd2 I I, 8 su 2 2 2 I I, 24 su 2 2 2 2 I I e 9 su dd2succ; vale 0 su rand51 e dd4.

Le corse SR1 e SR2 di quei termini vengono interrogate al loro livello, tipicamente dall'altro ramo dello stesso
fan. Sono safe nel senso locale (propagazione uniforme), ma non nel senso di Asperti e Chroboczek. Per cancellarle
PELCR deve seguire quella safeness durante la riduzione, come fa BOHM con i suoi flag: una marca sulle lettere
duplicate da una λ o da un'applicazione, portata nelle copie e nei residui (la discendenza di `lineage.patch` in
Safe-PELCR). Si cancellano poi solo le corse interamente safe in quel senso.

## 6. Dove ci si aspetta il guadagno

Sono ipotesi da misurare.

- **A parità di limite di ADDREV** le composizioni non cambiano (Corollario 1). Calano i passi del prodotto, le
  copie e la memoria. Safe-PELCR, dd3 I I a 1 M composizioni con limite 128: da 3,81 a 0,98 s e da 1.338 a 113 MB.
- **Le composizioni calano alzando il limite di ADDREV**, e le lettere fuse lo rendono possibile. 2 2 2 2 I I in
  Safe-PELCR:

  | limite | composizioni |
  |---:|---:|
  | 8 | 52.857 |
  | 128 | 4.641 |
  | 1023 | 1.953 |
  | 32768 | 1.661 |

  BOHM fa 260 interazioni. Senza limite serve la concatenazione senza espansione: oggi `canon_word` lavora sulle
  parole espanse e costa in modo quadratico.
- **Su dd3 I I** il limite non è la leva: l'esplosione non viene dalle catene unarie. La leva è il trasporto pigro,
  la seconda linea del ramo.

## 7. Implementazione minima (passo 3)

- `PELCR_SAFE=1` accende le lettere fuse, con le corse massimali; `PELCR_SAFE=2` tiene atomiche le corse safe
  (sotto); spento per default. `PELCR_SAFE_CLOSED=1` sostituisce R4 con R4′ per le corse safe (sperimentale:
  esatto solo senza annichilazioni miste).
- **Corse safe atomiche** (`PELCR_SAFE=2`, `FuseWordKeep`): in `WeightConcat` una corsa safe di uno dei due pesi
  che ricompare intera nella forma canonica resta la stessa lettera fusa, e le lettere intorno formano corse
  proprie. Il peso ricomposto è una sequenza di generatori. Se così il peso supera MAXLETTERS lettere, si torna alle
  corse massimali per quel peso. Nei messaggi fra rank ogni corsa fusa parte preceduta da un marcatore con la sua
  lunghezza (quando c'è posto), così chi riceve rifonde le stesse corse.
- **`PELCR_SAFE_ERASE=1` o `=2`** (esperimento, non corretto in generale: Proposizione 3): cancella le corse safe di
  lift 1 quando si forma un peso (con `=2` anche le stesse lettere non fuse nei residui). Implica R4′.
- **Tipo della lettera fusa.** I tipi 1-7 sono occupati; il tipo 0 è libero. La lettera fusa prende il tipo 0, con
  la voce più uno nel payload (21 bit): non è mai la lettera nulla. `L_RUN` resta com'è, e nessun test su `L_RUN`
  cambia. Il bit nel payload previsto il 2026-12-28 non serve più: la convivenza con le catene è quella voluta.
- **Modulo nuovo** `fused.c` con `h/fused.h`: tabella, internamento, espansione, scioglimento, riassunto e safe.
- **Fusione.** In `WeightConcat`, cioè in ADDREV: si espandono le lettere fuse, poi `canon_word`, poi si fondono le
  corse di $w$ semplici. In `MessageUnpack` i pesi ricevuti si rifondono: le voci sono locali e all'invio i pesi
  partono espansi.
- **Prodotto** (`symbolic.c`): R1, R3 e R4 in `product_core` quando le parole non hanno lettere esterne; i token
  della lettera fusa in `to_tokens` e `from_tokens`.
- **Limiti e stampe.** Il limite di ADDREV conta le lettere espanse, con le catene che un prodotto ne farebbe
  (Corollario 1). Con `PELCR_SAFE=1` il limite può superare MAXLETTERS/2: solo il peso fuso deve stare in
  MAXLETTERS lettere, e `WeightConcat` lavora in un buffer di qualunque lunghezza. Stampe e dump espandono le
  lettere fuse.
- **Statistiche.** Corse fuse, voci, quante safe, R1, R3, scioglimenti, annichilazioni miste.
- **`PELCR_SAFE_CHECK=1`.** Ogni prodotto con lettere fuse si ricalcola sulle parole espanse; a una differenza il
  programma si ferma. È il test differenziale dentro la macchina. I prodotti le cui parole espanse superano
  MAXLETTERS lettere non si controllano (si contano a parte).
- **Più rank.** Oltre MAXLETTERS lettere espanse un peso fuso non può partire verso un altro rank: serve il
  dizionario delle voci per coppia di rank.

## 8. Verifiche e misure (passi 2, 4, 5)

1. **Nucleo del prodotto:** parole casuali con lettere fuse e catene `L_RUN`, R1-R4 contro `product1` sulle parole
   espanse. È il porting di `fused_differential.py`.
2. **dd2 I I.** Tre varianti: `PELCR_REV=0`, ADDREV, ADDREV con `PELCR_SAFE=1 PELCR_SAFE_CHECK=1`.
   - Tutte e tre danno lo stesso risultato e le stesse famiglie.
   - ADDREV e ADDREV con safe fanno la stessa esecuzione: composizioni, fires, uni, nodi finali e pesi del grafo
     finale dopo l'espansione.
3. **Poi 2 2 2 I I, 2 2 2 2 I I, dd3 I I con budget**, e `scripts/test_classes.sh` con `PELCR_SAFE=1`.
4. **Misure per le tre varianti:**
   - composizioni, passi del prodotto, profondità della catena critica, memoria, tempo;
   - il contatore `mixed`;
   - il confronto con BOHM con e senza safe (`scripts/run_bohm.sh`, `NOSAFE=1`);
   - poi gli stessi termini con limiti di ADDREV più alti.

## 9. Stato (2027-01-01)

Implementazione, test e misure: `agents/MEMORY.md`, sezione "Ramo `safe-fresh`".

- `make test-safe`: 600.000 coppie di parole casuali, 0 differenze.
- `scripts/prova-safe.sh`: su dd2 I I, 2 2 2 I I, 2 2 2 2 I I e dd3 I I (con budget) le tre varianti danno la stessa
  forma normale, e ADDREV con e senza fusione fa la stessa esecuzione.
- **Passi del prodotto** da −14 % (2 2 2 I I) a −72 % (2 2 2 2 I I).
- **Composizioni di 2 2 2 2 I I al crescere del limite di ADDREV:**

  | limite | composizioni |
  |---:|---:|
  | 8 | 64.380 |
  | 32 | 13.748 (senza fusione si ferma) |
  | 4096 | 1.756 |

  BOHM fa 260 interazioni.
- **Annichilazioni miste** con le regole R1-R4: dd2 I I 2, 2 2 2 2 I I 4, dd3 I I 12. Sono tutte dello stesso tipo:
  una corsa safe di due lettere (un fan e un suo ramo) incontra una copia di sé che ADDREV ha allungato e
  `WeightConcat` ha rifuso in una voce più lunga.
- **Con R3′ o con le corse safe atomiche le annichilazioni miste sono 0** su questi termini. R4′ fa la stessa
  esecuzione della versione esatta con i limiti 8, 128 e 1023 (sezione 5).
- **Secondo tipo di annichilazione mista** (dd2succ, rand51 del test del read-back): la corsa fusa contro le stesse
  lettere non fuse. Senza R3″, R4′ sbaglia il risultato; con R3″ le miste vanno a 0 e R4′ torna giusto.
- **Batterie complete** (`test_classes.sh`, NP 1, 2 e 4): `PELCR_SAFE=1 PELCR_SAFE_CLOSED=1` (R4′, la semantica di
  BOHM) 45 test e 0 FAIL; `PELCR_SAFE=2 PELCR_SAFE_CHECK=1` 45 test e 0 FAIL.
- **Cancellazione delle corse di lift 1** (`PELCR_SAFE_ERASE`): sbaglia su dd2 I I, 2 2 2 I I e 2 2 2 2 I I, perché
  quelle corse vengono interrogate al loro livello da lettere che non sono loro copie (Proposizione 3). Serve prima
  la safeness di Asperti e Chroboczek seguita durante la riduzione.
- **Costo delle corse atomiche.** Più passi del prodotto delle corse massimali: +35 % su dd2 I I e +21 % su
  2 2 2 2 I I al limite 8, fino a 8 volte su 2 2 2 2 I I al limite 128. La strada pratica è `PELCR_SAFE=1` con R3′.
- **dd-n su iulia** (dd5, dd6, dd7 a 1, 16, 64 e 127 rank): `PELCR_SAFE=1` è neutro. Il tempo utile sta dentro la
  dispersione, e a 1 rank le composizioni sono le stesse. Su questi termini le catene di $w$ sono già compresse da
  `L_RUN`: su dd5 il peso più lungo ha 4 lettere, e i passi del prodotto calano dell'1,5 %.
