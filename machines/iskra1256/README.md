# Iskra-1256

Experimental internal component of the ROM interface (П6, drawing 3.055.150
variant 1). The eight-bit address counter wraps locally. Its high address,
command phase, stack and control timing are separate circuits. The caller
supplies their signals. Input select values 0–3 use nets 1–8, 85–92, 9–16
and 93–100 respectively. The other mux paths remain unresolved.

Test with `make test-iskra-p6`. The separate Iskra hardware research
repository compares this component with a structural Verilog model.
There is no session kind or machine boot support yet.

The reader packs the command line (counter bit 0), АП lines 1–7
(counter bits 1–7), АП lines 8–13 (page), then X1:30. This projection
does not determine the physical setting of X1:30. The strobe helper
predicts which decode enables a byte would assert if latched. Firmware
data and instruction boundaries must be established separately.

## 007-30 keyboard

The transaction model follows [3.040.259 ТО](https://retro-computer.ru/Lists/DocumentList/DispForm.aspx?ID=5)
table 1, section 6.2 and appendix 1. Contact IDs follow the manual.
The matrix on drawing 3.040.261 ends at S107. The drawing routes S108
to net 26 (Рус/лат) and S111 to net 25 (RS), reversing the appendix
labels. Use manual ID 108 for the separate Reset signal and 111 for LAT
until the physical variant is identified. No matrix byte is sent on Reset. Bit 7 follows the modifier behavior in 6.2.10.

The model accepts the first new press after D, clears the request on reading
the ready code and assumes a single interrupt enable per arm. These latch
lifetimes require hardware confirmation. It omits scan phase, debounce,
simultaneous-key priority and response timing. Test with
`make test-iskra-keyboard`.

## Decoder outputs

The decoder maps a latched byte to asserted lines on П4 and П5.
It follows 3.093.357 and 3.093.358. The component identifiers are
D numbers, separate from the placement numbers printed with a plus sign.
A zero mask means no output selected on the modeled package. It does
not imply a no-op. No control timing or arithmetic is inferred.
