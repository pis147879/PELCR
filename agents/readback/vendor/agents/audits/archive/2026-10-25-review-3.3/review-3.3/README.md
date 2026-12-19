# review-3.3 — interprete per la review di §3.3 (claude, 2026-10-25; aggiornato dopo 93f1004)

Implementazione diretta di §§3.1–3.3 di `main.tex` @ `780ebe5`: traduzione τ con profondità e lift, riduzione locale
decorata (certificati del carrier, distribuzione con router a event identity fresca), read-back V_G con store a livelli
e nomi di legante ⟨v, K_{<d}⟩; parse, controllo di pulizia, confronto modulo α con un riduttore di riferimento.

- `sg.py` grafi, τ, regole, read-back; `terms.py` termini, parser, riduttore di riferimento (β + distribuzione unilaterale).
- `run.py N STEPS` 16 termini di prova; `rand.py N STEPS SEED` termini casuali; `combo.py N STEPS SEED` combinazioni di
  combinatori; `strat.py` quattro strategie; `proj.py` distanza RB(G)→RB(G') a ogni passo (proiezione);
  `mutate.py {L1|noK}` mutazioni per controllare che i test discriminino; `lifo.py` esempio (λx (x)x)λy y con una sola
  parola LIFO; `fdup.py` esempio (λf (f)f)λxλy(x)y.
- `invariants.py [N] [STEPS] [SEED]` controlla, su riduzioni casuali, gli invarianti del Teorema `readback-totality`
  (commit 93f1004): reversibilità (stati della traccia distinti), limite di livello alle visite, legame ai rimbalzi,
  parametricità dell'argomento con una costante opaca. Esempio: `python3 invariants.py 40 100 1` → 120178 visite,
  64031 rimbalzi, 44587 attraversamenti di argomento, 0 violazioni. Con la mutazione "lift ignorati" segnala migliaia
  di violazioni, quindi il controllo discrimina.
- Dal commit 93f1004 i frame del read-back usano l'**indirizzo di famiglia** `fam_G(v) = (A_v, o_G(v))`, senza
  profondità, come nel paper; `sg.FULL_ADDRESS = True` ripristina l'indirizzo completo della versione precedente
  (stesso read-back su tutti i grafi provati).
- `sg.step_state` (una transizione, store con costanti opache), `sg.is_visit`, `sg.binder_name`: funzioni per gli script di analisi.
- Uso consigliato per gli agenti: dopo una modifica a §§3.1–3.5 di `main.tex`, aggiornare `sg.py` se cambiano le
  definizioni e rilanciare `run.py`, `proj.py` e `invariants.py`.
- Esiti: vedi `agents/REVIEW-3.3.md`.
