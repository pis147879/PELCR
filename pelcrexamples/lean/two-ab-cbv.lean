/- la scelta [a + b] risolta una volta sola prima di passarla al numerale due (2 rami)
   (nd/two-ab-cbv.plcr); una `fun` come ultimo argomento non vuole parentesi -/
import PELCR

variable {α : Type} (a b : α → α)

#reduce choice (fun (k : (α → α) → α → α) => k a) (fun k => k b) fun g => (fun f x => f (f x)) g
