/- a choice between Church numerals passed to a duplicating function (nd/choice-numerals.plcr) -/
import PELCR

def two {α : Type} (f : α → α) (x : α) : α := f (f x)
def three {α : Type} (f : α → α) (x : α) : α := f (f (f x))
def double {α : Type} (n : (α → α) → α → α) (f : α → α) (x : α) : α := n f (n f x)

#reduce double (choice two three)
