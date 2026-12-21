/- La sintassi del frontend Lean di PELCR su un termine solo: let su più righe (il corpo comincia
   alla colonna del let), binder con tipi e impliciti, una scelta parziale (choice two),
   <| e $, una fun come ultimo argomento.  Lo stesso termine nel linguaggio di PELCR:
   lean/let-layout.plcr -/
import PELCR

universe u

def two {α : Sort u} (f : α → α) (x : α) : α := f (f x)

/-- `choice two` è `fun b => choice two b` -/
def pick := choice two

#reduce
  let d := fun (x : Nat) => x x   -- i tipi non contano: x x non è tipabile
  let n := pick fun f x => f x
  n <| d $ fun y => y
