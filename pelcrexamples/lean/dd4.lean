/- delta delta four (dd4.plcr): un termine con una forma normale enorme -/
def delta := fun x => x x
def four := fun f x => f (f (f (f x)))

#reduce delta <| delta <| four
