-- (λx.λy.y) (two I) (ki.plcr)
def kduei := (fun x y => y) ((fun f g => f (f g)) (fun z => z))

#reduce kduei
