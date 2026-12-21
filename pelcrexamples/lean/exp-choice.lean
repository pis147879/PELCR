/- ([2 + 3])[1 + 2] con i numerali di Church: (m)n = n^m (nd/exp-choice.plcr) -/
import PELCR

def one := fun f x => f x
def two := fun f x => f (f x)
def three := fun f x => f (f (f x))
def four := fun f x => f (f (f (f x)))
def five := fun f x => f (f (f (f (f x))))

#reduce choice two three (choice one two)
