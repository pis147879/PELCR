delta = λx (x x)
two = λf λx (f (f x))
three = λf λx (f (f (f x)))
cnot = λb λt λf (b f t)
ctru = λt λf t
main = (delta (delta three) cnot ctru)
