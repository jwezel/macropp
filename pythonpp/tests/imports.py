import math
print(math.sqrt(16))
print(math.pi)

from math import sqrt, pi
print(sqrt(25))
print(pi)

from math import sqrt as s
print(s(36))

import math as m
print(m.floor(3.9))

import math, sys
print(m.ceil(2.1))
print(sys.version)

try:
    import missing
except ImportError:
    print("no module")
