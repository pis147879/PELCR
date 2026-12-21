/- Preludio del frontend Lean di PELCR: la scelta non deterministica di ND-PELCR.

   PELCR non legge questo file (`import` viene saltato e `choice` è predefinita): serve perché i
   termini tipabili degli esempi siano anche file Lean validi, per esempio
     lean -o PELCR.olean PELCR.lean
     LEAN_PATH=.:$(lean --print-libdir) lean two-ab.lean -/
universe u

/-- `choice t u` è la scelta [t + u] di ND-PELCR -/
axiom choice {α : Sort u} : α → α → α
