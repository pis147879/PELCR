-- delta delta three (dd3.plcr)
def delta := fun x => x x
def three f x := f (f (f x))

#reduce delta (delta three)
