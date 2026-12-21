-- x |> f è f x: a |> two |> three è three (two a), cioè a applicata sei volte
def two := fun f x => f (f x)
def three (f) (x) := f (f (f x))

#reduce a |> two |> three
