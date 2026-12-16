# Iskra-1256

Experimental internal component of the ROM interface (П6, drawing 3.055.150
variant 1). The eight-bit address counter wraps locally. Its high address,
command phase, stack and control timing are separate circuits. The caller
supplies their signals. Input select values 0–3 use nets 1–8, 85–92, 9–16
and 93–100 respectively. The other mux paths remain unresolved.

Test with `make test-iskra-p6`. The separate Iskra hardware research
repository compares this component with a structural Verilog model.
There is no session kind or machine boot support yet.
