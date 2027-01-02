# Trasporto pigro in PELCR: prima definizione

Seconda linea del ramo `safe-fresh` (piano del 2027-01-01). Prima la definizione formale e una proposizione di
correttezza, poi l'implementazione. **Ambito** (Marco, 2027-01-01): un rank, senza MPI. A più rank si torna dopo:
un residuo rinviato non manda messaggi, quindi il guadagno si sommerebbe a quello sulla comunicazione.

## 1. La combustione

Riferimenti: il paper di Safe-PELCR, sezione "Half-combustion", e `NodeCombustion` in `combustion.c`.

**Archi e nodi.**
- Un arco va da una sorgente $u$ a un bersaglio $n$, porta un peso positivo e ha un segno a ciascun capo.
- Gli archi arrivati a $n$ restano memorizzati su uno dei due lati di $n$.

**Composizione.** Un arco che arriva a $n$ si compone con ogni arco memorizzato sul lato opposto. Per i pesi $a$
dell'arco che arriva (da $u$) e $b$ dell'arco memorizzato (da $v$), il prodotto $a^*b$ è 0 oppure $b'a'^*$.

**Fire.** Se il prodotto non è 0 e nessun residuo è 1, nasce un nodo nuovo $m$ (la "sorgente fresca") con due archi
residui, mandati come azioni:
- $m\to u$ con peso $b'$;
- $m\to v$ con peso $a'$.

I due archi hanno segni opposti in $m$. Gli arrivi successivi a $m$ vengono dai residui delle composizioni fatte
in $u$ con $m\to u$ (lato di $u$) e in $v$ con $m\to v$ (lato di $v$). Una composizione in $m$ accoppia un arrivo del
lato di $u$ con uno del lato di $v$: è lì che si incontrano le due metà del cammino $u$–$n$–$v$.

**Ottimizzazione dell'uno.** Se un residuo è 1 (per esempio $a'=1$), il nodo nuovo si identifica con la sorgente di
quell'arco. Resta un solo arco, $v\to u$ con peso $b'$, e l'arco memorizzato si toglie. È corretta perché l'arco di
peso 1 non cambia nessun cammino.

## 2. Il trasporto

**Definizione 1.** Una composizione è un *trasporto* quando un residuo è l'altro ingresso invariato e l'altro è il
primo ingresso traslato. Per il lemma "Transport" del paper, se $B_X>T_Y$ allora $X^*Y=Y(\tau_{D(Y)}X)^*$:
- $X$, la parola alta, passa dall'altra parte traslata di $D(Y)$;
- $Y$ torna indietro invariata.

Entrambi i residui sono non vuoti, quindi ogni trasporto è un fire (Proposizione 1 di `combustioni.md` in
Safe-PELCR): un nodo nuovo e due azioni.

**Dati su dd3 I I** (MEMORY, 2026-12-30; Safe-PELCR, `combustioni.md`):
- il 99,3 % delle composizioni sono trasporti, e solo lo 0,74 % legge davvero le parole;
- delle copie delle 10 parole più frequenti ne viene letta almeno una volta lo 0,47 %;
- le copie portate (le parole 2176 e 2178, con $p$ e $q$) per il 66 % non entrano mai in una composizione: arrivano
  a un nodo senza archi sull'altro lato e aspettano;
- una parola annichilata ha fatto in media 110–140 trasporti prima.

Il lavoro è quasi tutto nel portare copie che poi nessuno legge.

**Perché non basta "non creare il nodo".** Identificare $m$ con $v$, come fa l'ottimizzazione dell'uno, è corretto
solo se $a'=1$. Con $a'=\tau X\neq1$ resterebbe un anello $v\to v$ con peso $\tau X$. E i residui che tornano
attraverso $m\to u$ arriverebbero a $v$, dove incontrerebbero gli archi memorizzati in $v$ invece degli arrivi del
lato di $v$ in $m$. Cambierebbero gli incontri: è il punto che la ROADMAP lasciava da definire.

## 3. Definizione: il residuo parcheggiato

**Definizione 2 (trasporto pigro).** In un fire che è un trasporto, con $u$, $v$ e il nodo nuovo $m$ tutti caldi:
- si crea $m$ come sempre;
- si manda subito il residuo $m\to u$, la parola bassa $Y$ invariata;
- il residuo $m\to v$, la parola alta traslata $\tau X$, resta *parcheggiato* in $m$, senza azione.

**Regola di rilascio.** Il residuo parcheggiato parte, come azione normale, al primo arrivo in $m$ dal lato di $u$.
È un residuo di una composizione fatta in $u$ con $m\to u$: un fire, un'ottimizzazione dell'uno che sposta un arco
verso $m$, o un ADDREV diretto a $m$.

**Casi esclusi, in cui il trasporto resta quello di sempre:**
- un trasporto che crea un nodo freddo (`sto == OUT`);
- ogni composizione che non è un trasporto;
- le parole con lettere esterne.

**Quale metà parcheggiare.** Una sola: quella che porta la parola alta. La scelta opposta (parcheggiare $Y$ e mandare
$\tau X$) è simmetrica e va misurata anch'essa (sezione 5).

## 4. Proposizione di correttezza

**Proposizione 4.** Sia $E$ un'esecuzione completa della macchina su un rank e $L$ l'esecuzione con i trasporti
pigri, con le stesse scelte dove sono definite. Allora:
- il grafo finale (freddo) di $L$ ha gli stessi cammini regolari di bordo di quello di $E$, con gli stessi pesi;
- quindi $L$ dà la stessa osservazione, la stessa forma normale e lo stesso `Result`.

Le riduzioni di famiglia contate possono calare: mancano quelle nei rami mai rilasciati.

*Schema di prova.*

1. **Un residuo rilasciato.** Rinviarlo cambia solo l'ordine delle azioni. Per l'adeguatezza della semionda di
   combustione (il paper, "Adequacy with respect to GoI") il risultato di un'esecuzione completa e giusta non
   dipende dall'ordine.
2. **Un residuo mai rilasciato.** Nessun arrivo del lato di $u$ raggiunge mai $m$. Un cammino retto che attraversa $m$
   usa entrambi i suoi archi, $m\to u$ e $m\to v$, perché $m$ non ha altri archi in uscita. Per proseguire oltre $u$
   deve attraversare $u$ da un lato all'altro. Quell'attraversamento è una composizione in $u$ con $m\to u$, il cui
   residuo verso la sorgente arriverebbe in $m$: contraddizione. Resta il caso in cui il cammino finisce in $u$, cioè
   $u$ è di bordo (freddo), che la Definizione 2 esclude. Quindi nessun cammino regolare di bordo passa per $m$.
3. **Cosa si può togliere.** Tutti i cammini costruiti a partire dal residuo parcheggiato, cioè il viaggio di $X$ oltre
   $v$ e le sue copie, passano per $m$. Toglierli non cambia i cammini regolari di bordo. ∎

**Obblighi aperti** (da chiudere prima dell'implementazione, o da controllare con le misure):

- **EOT e hold.** Finché il residuo è parcheggiato, il lato di $v$ da cui arriverebbe resta aperto. Non si può
  mandare l'EOT senza l'arco, perché un arco dopo l'EOT viola il protocollo. Un lato aperto blocca la scoperta degli
  archi unari (EOTADD) e quindi ADDREV in $v$: meno ottimizzazioni, forse più lavoro altrove. Un rank semplifica
  l'ordine ma non toglie il problema. Da misurare; in alternativa, un EOT "condizionato" che il rilascio ritira.
- **Nodi freddi.** La prova usa che $u$ sia caldo e che i cammini del grafo finale non passino per nodi caldi. Va
  verificato sulle regole dei nodi freddi (MEMORY, principi di Marco): un nodo nato freddo non compone, e un arco verso
  un nodo freddo è freddo. Per prudenza un trasporto che tocca un nodo freddo resta quello di sempre.
- **ADDREV e l'ottimizzazione dell'uno in $u$.** Contano come arrivi del lato di $u$ (Definizione 2), ma va
  controllato che ogni passaggio di un cammino attraverso $u$ con $m\to u$ produca un messaggio verso $m$. Con
  `revkeep` e hold un arco può restare in $u$ con peso 1 senza mandare subito il residuo.
- **Memoria e garbage.** I nodi con un residuo mai rilasciato restano in memoria finché il termine non finisce (il
  backend non termina mai): serve una pulizia al reset, o un contatore.
- **Famiglie.** `test_classes.sh` confronta le famiglie fra NP e varianti. Con il trasporto pigro possono calare
  legittimamente, quindi il controllo va sostituito dal confronto della forma normale e del `Result`.

## 5. Misure prima di implementare

Nella copia strumentata (`OUTPUT/speculative-safe/depth-lineage-instrumentation.diff`, un rank, dd3 I I con finestra):

1. Per ogni nodo nato da un trasporto: se e quando riceve il primo arrivo dal lato di $u$ (il rilascio), e quanto
   dopo la nascita.
2. Per i residui mai rilasciati: le composizioni del loro sottoalbero di discendenza. È il lavoro che il trasporto
   pigro toglierebbe.
3. Le stesse due misure parcheggiando l'altra metà ($Y$ invece di $\tau X$).
4. Quanti lati restano aperti per un residuo parcheggiato, e quanti ADDREV si perderebbero per questo.

Se la misura 2 dà un risparmio grande rispetto alla 4, si implementa `PELCR_LAZY=1` a un rank:
- il residuo parcheggiato sta nel nodo $m$ (un puntatore al messaggio pronto);
- il rilascio avviene in `EdgeArrival` al primo arrivo dal lato giusto;
- statistiche: parcheggiati, rilasciati, mai rilasciati.

Verifiche: forma normale e `Result` uguali su tutti gli esempi, prima a un rank.

## 6. Risultati delle misure (2027-01-02)

Strumentazione, script e tabelle complete sono in `OUTPUT/trasporto-pigro/` sul Mac. Il registro degli eventi
(`PELCR_LAZYLOG`, un rank) non cambia l'esecuzione, e L si calcola sul registro come minimo punto fisso
(`README.md` in quella cartella). Tutte le corse sono a un rank, con i default (ADDREV e hold accesi).

**Sulle esecuzioni complete ogni residuo parcheggiato viene rilasciato**, con tutte e due le metà: dd2 I I
(350 trasporti caldi), dd3 (947), dd2succ (141) e dd4 (11.110). Il trasporto pigro non toglie nessuna
composizione: cambia solo l'ordine. Il rilascio arriva in mediana da 28 a 472 composizioni dopo, parcheggiando
la metà alta, e intanto si perdono ADDREV per i lati aperti: 45 su 87 su dd2 I I, 100 su 269 su dd3, 734 su 2.793
su dd4. Parcheggiando la metà bassa se ne perdono meno (21, 24 e 168). Il calcolo non dice quanto lavoro in più
costerebbero quelle ADDREV mancate: su dd4 ADDREV porta il lavoro da 3.856.550 a 52.987 composizioni.

**Su dd3 I I, dentro finestre di E:**

| finestra di E | trasporti caldi | composizioni di L, metà alta | tolto | composizioni di L, metà bassa | tolto |
|---:|---:|---:|---:|---:|---:|
| 50.385 | 94,5 % | 3.564 | 92,9 % | 15.609 | 69,0 % |
| 200.378 | 98,1 % | 10.645 | 94,7 % | 67.027 | 66,5 % |
| 600.314 | 99,1 % | 18.721 | 96,9 % | 204.324 | 66,0 % |
| 1.000.252 | 99,2 % | 22.439 | 97,8 % | 341.344 | 65,9 % |

- **Misura 1.** In E il 99,3 % dei nodi nati da un trasporto riceve un arrivo dal lato di $u$, quasi sempre uno
  solo, in mediana 427 composizioni dopo. In L, parcheggiando la metà alta, si rilasciano 10.940 residui sui
  20.221 che nascono, e dopo 600.000 composizioni di E non se ne rilascia più nessuno.
- **Misura 2.** Il lavoro tolto va dal 93 al 98 % della finestra. Il numero delle composizioni di L cresce molto
  più piano di quello di E: da 600.000 a 1.000.000 aggiunge 3.718 composizioni, tutte trasporti il cui residuo
  resta parcheggiato.
- **Perché.** Fra i residui parcheggiati nati prima di 10.000 composizioni, 104 non ricevono mai un arrivo dal
  lato di $u$ in 600.000 composizioni di E (71 nati nelle prime 2.500, la fase β). Attraverso catene profonde
  (oltre 60 livelli) bloccano quasi tutto il resto. Nel grafo dei bloccanti non ci sono cicli (finestra di
  50.000). È coerente con la misura del 2026-12-30: il 94 % delle copie discende da 10 parole della fase β.
- **Misura 3.** ADDREV evitate nei sottoalberi tolti: 80 su 547. ADDREV perse per i lati aperti: 284 delle 467
  che esistono in L.
- **Misura 4.** I nodi con un residuo parcheggiato sono i mai rilasciati: 9.281 a 1 M composizioni, circa 4 MB,
  contro 655.199 nodi vivi in E allo stesso momento. L non crea 972.771 nodi.

**Cautele.**
- Una finestra gonfia il lavoro tolto: dd4 fermata a 20.000 composizioni (il 38 % della corsa) ne toglie il
  24,7 %, mentre la corsa completa ne toglie 0.
- Su dd3 I I la domanda decisiva è se le radici della fase β vengano mai rilasciate. Se sì, L fa prima o poi lo
  stesso lavoro di E, in un altro ordine. Se no, conta la Proposizione 4: L dà la forma normale con pochissimo
  lavoro. Lo dice solo un'esecuzione completa di L.
- Le ADDREV perse possono aumentare il lavoro di L in modo che il calcolo non vede.

**Conseguenza per l'implementazione.** Sui termini che terminano non c'è guadagno da aspettarsi, solo un costo in
ADDREV. La verifica di dd3 I I richiede `PELCR_LAZY=1` a un rank, con l'EOT parcheggiato insieme al residuo (il
lato resta aperto fino al rilascio): si lascia girare L fino alla fine e si legge la forma normale.
