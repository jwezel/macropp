import pkg
print(pkg.value)

import pkg.mod
print(pkg.mod.x)
print(pkg.mod.f())

from pkg import mod
print(mod.x)

from pkg.mod import f
print(f())

import pkg.mod as m
print(m.x)

import pkg.sub.mod
print(pkg.sub.mod.x)
print(pkg.sub.subvalue)
print(pkg.sub.mod.f())

from pkg.sub.mod import f as g
print(g())
