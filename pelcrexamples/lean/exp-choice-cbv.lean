/- ([2 + 3])[4 + 5] con ogni scelta risolta una sola volta prima di usarne il valore
   (nd/exp-choice-cbv.plcr) -/
import PELCR

def two := fun f x => f (f x)
def three := fun f x => f (f (f x))
def four := fun f x => f (f (f (f x)))
def five := fun f x => f (f (f (f (f x))))

#reduce
  choice (fun k => k two) (fun k => k three) fun m =>
    choice (fun k => k four) (fun k => k five) fun n => m n
