-- delta delta two (dd2.plcr): la forma normale è il numerale di Church 256.
-- Non è tipabile in Lean (x x), ma il frontend non controlla i tipi.
def delta := fun x => x x
def two := fun f x => f (f x)

#reduce delta (delta two)
