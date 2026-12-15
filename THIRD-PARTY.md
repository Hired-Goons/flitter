# Third-party material

## open-field

flitter is built with open-field's tools and against its header (`module/build_r6e_card.h`), and the page code in
`flitter/flitter.cpp` (`number_text`, `paint_centred`, `place_said`, `say_page` and the page's layout) follows
open-field's example pack `crush` (`examples/crush/crush.cpp`).

open-field: https://github.com/LaP0573/open-field, MIT License:

> MIT License
>
> Copyright (c) 2026 open-field contributors
>
> Permission is hereby granted, free of charge, to any person obtaining a copy
> of this software and associated documentation files (the "Software"), to deal
> in the Software without restriction, including without limitation the rights
> to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
> copies of the Software, and to permit persons to whom the Software is
> furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in all
> copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
> IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
> FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
> LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
> OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
> SOFTWARE.

## The filter's design

The filter in `flitter/flitter_dsp.h` is the trapezoidal (TPT) state-variable filter as described by Andrew Simper
(Cytomic, "Linear Trapezoidal Integrated SVF") and Vadim Zavalishin ("The Art of VA Filter Design"). The fixed-point
code here is this repo's own.

## This repository's own licence

MIT: see [LICENSE](LICENSE). The hummingbird artwork in `flitter/art/` was made for this pack and is under the same
licence.
