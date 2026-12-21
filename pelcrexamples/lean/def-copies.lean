/- a def with a choice used twice: each copy gets fresh choice codes (nd/def-copies.plcr) -/
import PELCR

def c := choice (fun x => x) (fun y z => z)

#reduce c c
