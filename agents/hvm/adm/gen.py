import sys
# gen.py name n1,n2,...  tail   -> HVM4 file: ((n1 n2) n3)... applied to tail args, every numeral occurrence its own definition (distinct dup labels)
name, nums, tail = sys.argv[1], [int(x) for x in sys.argv[2].split(',')], sys.argv[3]
L = ["@id = λx. x", "@ctru = λt. λf. t", "@cfal = λt. λf. f", "@cnot = λb. λt. λf. b(f, t)"]
for i, n in enumerate(nums):
    body = "x"
    for _ in range(n): body = f"f({body})"
    L.append(f"@n{i} = λ&f. λx. {body}")
args = [f"@n{i}" for i in range(1, len(nums))]
if tail == "II": args += ["@id", "@id"]
elif tail == "nottrue": args += ["@cnot", "@ctru"]
L.append(f"@main = @n0({', '.join(args)})" if args else "@main = @n0")
open(name + ".hvm", "w").write("\n".join(L) + "\n")
