import os, sys
_HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, _HERE)
def _find_review():
    d = _HERE
    for _ in range(6):
        cand = os.path.join(d, 'agents', 'review-3.3')
        if os.path.isdir(cand):
            return cand
        d = os.path.dirname(d)
    raise RuntimeError('agents/review-3.3 not found (sg.py, terms.py, combo.py)')
sys.path.insert(0, _find_review())
