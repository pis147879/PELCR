/- (delta)[two + three]: delta duplicates the choice before it is resolved
   (nd/delta-choice.plcr) -/
import PELCR

def delta := fun x => x x
def two := fun f x => f (f x)
def three := fun f x => f (f (f x))

#reduce delta (choice two three)
