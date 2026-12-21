/- (([prodotto + somma])[3 + 7])[2 + 1] con i numerali di Church (nd/prodsum.plcr) -/
import PELCR

def prod := fun m n f => m (n f)
def sum := fun m n f x => m f (n f x)
def one := fun f x => f x
def two := fun f x => f (f x)
def three := fun f x => f (f (f x))
def seven := fun f x => f (f (f (f (f (f (f x))))))

#reduce choice prod sum (choice three seven) (choice two one)
