## C++ projects

### Development tools to use

- meson
- conan

### Code format

- prefer PascalCase for all top-level C++ definitions (class, struct, enum, free function)
- prefer lower case camelCase for definitions inside classes and structs (member functions and member variables)
- prefer snake_case for file names
- format code with c++format (cxxformat)
	- maximum line length 128
	- indentation size 2
- do not start function names with a verb for functions whose main responsibility is to return a value (pull logic)
- do start function names with a verb for  functions whose main responsibility is a side effect (push logic)

### Testing

- use doctest

### Program infrastructure

- clipp for CLI arguments
	- prefer joinable flags
- glaze for serialization and config
	- Prefer YAML format for human-written config, JSON for automatic config
	- Prefer BSON for wire serialization

## Git

- Switch to ssh URI
