# agents/

Cartella di lavoro per gli agenti AI (Claude, Codex, …) che operano su PELCR.

- `MEMORY.md`: fatti stabili sul repository, vincoli e decisioni prese.
  Va letto all'inizio di ogni sessione e aggiornato quando si scopre o si decide qualcosa di durevole.
- `ROADMAP.md`: obiettivi in corso e prossimi passi, con il loro stato.
- `paper/`: bozza del paper sui safe operators in DVR e note di lettura (indicazioni nella ROADMAP).

## Regole

- Non modificare i sorgenti (`*.c`, `h/*.h`, `parser.y`, `les.fl`, `Makefile*`) senza consenso esplicito.
- Gli output generati vanno in `GML/`, `OUTPUT/` o `REPORTS/` (ignorati da git), non nella root.
- Commit e push solo su richiesta.
