/- la stessa espressione con ogni scelta risolta una sola volta prima di usarne il valore
   (nd/prodsum-cbv.plcr) -/
import PELCR

def prod := fun m n f => m (n f)
def sum := fun m n f x => m f (n f x)
def one := fun f x => f x
def two := fun f x => f (f x)
def three := fun f x => f (f (f x))
def seven := fun f x => f (f (f (f (f (f (f x))))))

#reduce
  choice (fun k => k prod) (fun k => k sum) fun o =>
  choice (fun k => k three) (fun k => k seven) fun m =>
  choice (fun k => k two) (fun k => k one) fun n => o m n
