try:
    try:
        x = 1 / 0
    except ZeroDivisionError:
        raise ValueError("implicit")
except ValueError as e:
    print(e)
    print(e.__context__)
    print(e.__suppress_context__)

try:
    try:
        x = 1 / 0
    except ZeroDivisionError as e:
        raise ValueError("explicit") from e
except ValueError as e:
    print(e)
    print(e.__cause__)
    print(e.__context__)
    print(e.__suppress_context__)
