-- delta two (d2.plcr)
def delta := λ x => x x
def two := λ f x => f (f x)

#reduce delta two
