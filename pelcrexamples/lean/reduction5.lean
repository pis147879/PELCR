/- ND-PELCR, Fig. reduction5 (nd/reduction5.plcr):
   fun x y => (fun z => z (z y)) (fun w => choice x y w)
     ->*  fun x y => choice (x (choice (x y) (y y))) (y (choice (x y) (y y))) -/
import PELCR

#reduce fun x y => (fun z => z (z y)) (fun w => choice x y w)
