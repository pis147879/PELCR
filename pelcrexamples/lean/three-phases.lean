/- ND-PELCR, worked reduction with three phases (beta, choice, beta) (nd/three-phases.plcr):
   (fun x => choice (x delta) (y x) y) (fun z => z)  ->*  choice (y y) (y (fun z => z) y)  (y free) -/
import PELCR

def delta := fun d => d d

#reduce (fun x => choice (x delta) (y x) y) (fun z => z)
