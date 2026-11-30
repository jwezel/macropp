import random
import time
import string
import os

x = random.seed(1)
print(random.randint(1, 1))
print(random.choice([10]))
print(random.uniform(1, 1))
print(random.randrange(1, 2))
xs = [1]
y = random.shuffle(xs)
print(xs)

print(time.time() > 0)
print(time.perf_counter() > 0)
z = time.sleep(0)
print("slept")

print(string.ascii_lowercase)
print(string.digits)
print(string.punctuation)

print(os.sep)
print(os.name)
print(os.getcwd() != "")
print(os.getenv("PYTHONPP_SURELY_MISSING"))
