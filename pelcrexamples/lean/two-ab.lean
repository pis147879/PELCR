/- il numerale due copia la scelta [a + b]: ogni copia sceglie per conto suo (4 rami)
   (nd/two-ab.plcr) -/
import PELCR

variable {α : Type} (a b : α → α)

#reduce (fun f x => f (f x)) (choice a b)
