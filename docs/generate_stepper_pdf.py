from fpdf import FPDF

class PDF(FPDF):
    def header(self):
        self.set_font('Helvetica', 'B', 15)
        self.cell(0, 10, 'PicoMite Stepper Motor Control Reference', 0, 1, 'C')
        self.ln(10)

    def footer(self):
        self.set_y(-15)
        self.set_font('Helvetica', 'I', 8)
        self.cell(0, 10, f'Page {self.page_no()}', 0, 0, 'C')

    def chapter_title(self, num, label):
        self.set_font('Helvetica', 'B', 12)
        self.cell(0, 10, f'{num} {label}', 0, 1, 'L')
        self.ln(2)

    def chapter_body(self, body):
        self.set_font('Helvetica', '', 11)
        self.multi_cell(0, 5, body)
        self.ln()

    def code_block(self, code):
        self.set_font('Courier', '', 10)
        self.set_fill_color(240, 240, 240)
        self.multi_cell(0, 5, code, fill=True)
        self.ln()

pdf = PDF()
pdf.add_page()

# 1. Overview
pdf.chapter_title('1.', 'Overview')
pdf.chapter_body(
    "The STEPPER command provides a comprehensive system for controlling up to 4 stepper motor axes (X, Y, Z, and a rotary A axis) "
    "with support for G-code execution, acceleration planning, and hardware limit switches. "
    "It uses a dedicated 100kHz interrupt timer for smooth pulse generation. It is in the RP2350 versions only."
)

# 2. Initialization & Configuration
pdf.chapter_title('2.', 'Initialization & Configuration')

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '2.1 Initialization', 0, 1)
pdf.code_block("STEPPER INIT [arc_tolerance] [,buffer_size] [,estop_pin] [,estop_keep_enabled]")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5, 
    "Initializes the stepper subsystem. Must be called before any other STEPPER commands.\n"
    "- arc_tolerance: (Optional) Tolerance for arc segmentation in mm (default: 0.5; see STEPPER ARC).\n"
    "- buffer_size: (Optional) Size of the G-code lookahead buffer (default: 32, max: 1024).\n"
    "- estop_pin: (Optional) Hardware emergency-stop input pin (active low). It is given a pull-up, so an "
    "unconnected or open E-STOP input reads as released.\n"
    "- estop_keep_enabled: (Optional) 0 (default) = disable drivers on E-STOP, 1 = keep drivers enabled on E-STOP.\n"
    "The first two may be given in either order: a value between 0 and 1 is the arc tolerance, and a whole "
    "number of 16 or more is the buffer size.\n"
    "The stepper's timer is PWM slice 10, so STEPPER INIT gives 'Stepper timer slice in use' when that slice "
    "is used for PWM audio, the backlight or the camera, or by a PWM10 pin, and 'Stepper incompatible with "
    "FAST TIMER' when the fast timer input is set up. I2S audio can be used with the stepper."
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '2.2 Axis Configuration', 0, 1)
pdf.code_block("STEPPER AXIS axis, step_pin, dir_pin [, enable_pin] [, dir_invert] [, steps_per_unit] [, max_vel] [, max_accel] [, home_backoff_mm]")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5, 
    "Configures a specific axis (X, Y, Z, or A).\n"
    "- axis: X, Y, Z, or A. A is a rotary slave axis (units are degrees).\n"
    "- step_pin/dir_pin: GPIO pins for Step and Direction signals.\n"
    "- enable_pin: (Optional) GPIO pin for Enable signal (active low). It starts inactive (high): the driver "
    "is off until STEPPER RUN or STEPPER ENABLE turns it on, or on at once if they already have.\n"
    "- dir_invert: (Optional) 1 to invert direction, 0 otherwise.\n"
    "- steps_per_unit: (Optional) Steps required to move 1mm (X/Y/Z) or 1 degree (A).\n"
    "- max_vel: (Optional) Maximum velocity in mm/min (X/Y/Z) or deg/min (A).\n"
    "- max_accel: (Optional) Maximum acceleration in mm/s^2 (X/Y/Z) or deg/s^2 (A).\n"
    "- home_backoff_mm: (Optional) Homing switch clear/backoff distance in mm (X/Y/Z only; ignored for A).\n"
    "A pin is given by its pin number or by its GP name (eg, GP2)."
)
pdf.ln(2)
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Step pulses: a STEP pulse is high for one tick of the stepper's timer, about 10 us, which suits every "
    "common driver.\n"
    "Step-rate limit: the emitted step rate is capped at 50 kHz - one step every two 100 kHz "
    "ISR ticks, so the low interval between pulses is always a full ISR period. If "
    "max_vel x steps_per_unit exceeds 50000 steps/s the axis cannot reach the requested speed. "
    "This is not an error: the axis is configured and runs at the capped speed, and a warning is "
    "printed reporting the actual maximum achievable (50000 / steps_per_unit, shown in mm/min, or "
    "deg/min for A). To raise an axis' top speed, reduce its steps_per_unit (e.g. coarser "
    "microstepping)."
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '2.3 Live Re-tuning', 0, 1)
pdf.code_block("STEPPER TUNE axis [, dir_invert] [, steps_per_unit] [, max_vel] [, max_accel] [, home_backoff_mm]")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Adjusts the motion parameters of an already-configured axis without closing and "
    "re-initialising the stepper subsystem - useful for interactively tuning an axis. "
    "Unlike STEPPER AXIS, it never changes the step/dir/enable pins.\n"
    "Only permitted when no motion is executing and the G-code buffer is empty.\n"
    "Any subset of parameters may be supplied; omit a value (leave the comma) to keep the "
    "current setting. At least one parameter must be given.\n"
    "- axis: X, Y, Z, or A.\n"
    "- dir_invert: (Optional) 1 to invert direction, 0 otherwise.\n"
    "- steps_per_unit: (Optional) Steps to move 1mm (X/Y/Z) or 1 degree (A).\n"
    "- max_vel: (Optional) Maximum velocity in mm/min (X/Y/Z) or deg/min (A).\n"
    "- max_accel: (Optional) Maximum acceleration in mm/s^2 (X/Y/Z) or deg/s^2 (A).\n"
    "- home_backoff_mm: (Optional) Homing switch clear/backoff distance in mm (X/Y/Z only).\n\n"
    "max_vel, max_accel, dir_invert and home_backoff_mm take effect on the next move.\n"
    "Changing steps_per_unit preserves the raw step count (the motor has not physically "
    "moved), so the known machine position is invalidated: the configured soft limits are "
    "rescaled to keep the same working envelope, and you must re-home (G28) or re-issue "
    "STEPPER POSITION before further motion can be queued.\n"
    "As with STEPPER AXIS, the 50 kHz step-rate cap applies: if the resulting "
    "max_vel x steps_per_unit exceeds 50000 steps/s a non-fatal warning reports the actual "
    "maximum achievable speed.\n"
    "Example: STEPPER TUNE X,,80          ' change only steps/mm\n"
    "Example: STEPPER TUNE Y,,,3000,750   ' change only max velocity and acceleration"
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '2.4 Limits & Safety', 0, 1)
pdf.code_block("STEPPER HWLIMITS x_min, y_min, z_min [,x_max, y_max, z_max [,invert_mask]]")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Configures hardware limit switch pins. Pins must be mutually exclusive with "
    "AXIS/SPINDLE/E-STOP, except min and max may share the same pin on the same axis. "
    "Use 0 in any max-pin slot to leave it unassigned.\n\n"
    "Default polarity is active-low (triggered when grounded); the firmware enables a "
    "pull-up on each such pin so an open switch reads HIGH. The optional invert_mask "
    "marks pins as active-high instead - useful when wiring a TMC2209 DIAG output "
    "directly to the input. Active-high pins are configured with a pull-down.\n\n"
    "invert_mask bit positions:\n"
    "  bit 0 = X_MIN   bit 1 = Y_MIN   bit 2 = Z_MIN\n"
    "  bit 3 = X_MAX   bit 4 = Y_MAX   bit 5 = Z_MAX\n"
    "Example: invert_mask = 7 marks all three minimum pins as active-high.\n\n"
    "If a min and max on the same axis share one physical pin, the corresponding "
    "invert_mask bits must agree (a single GPIO can only have one polarity). "
    "Mismatched bits are rejected at parse time."
)
pdf.ln(2)

pdf.code_block("STEPPER LIMITS axis, min_mm, max_mm")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5, "Sets soft limits for an axis (X, Y, or Z) in mm. The A axis has no soft limits.")
pdf.ln(2)

pdf.code_block("STEPPER ESTOP")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5, "Software emergency stop: halts motion immediately, clears buffer, and turns spindle off. Drivers are disabled unless estop_keep_enabled was set to 1 in STEPPER INIT.\nIf an INIT estop_pin is configured, hardware E-STOP is monitored in ISR and terminates processing immediately under all circumstances (including homing). A hardware E-STOP or limit trip is reported on the console (and by PEEK(STEPPER STATUS)); clear the switch, re-home (G28) or set the position, then STEPPER RUN.")
pdf.ln(2)

pdf.code_block("STEPPER ENABLE X|Y|Z|A|ALL [, 0|1]")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Drives the enable pin of one axis, or of every axis when ALL is given. The second "
    "argument enables (1, the default) or disables (0) the driver; the pin is driven "
    "active low. An axis with no enable_pin configured in STEPPER AXIS reports an error, "
    "except under ALL, where axes without an enable pin are skipped.\n"
    "Disabling removes holding torque - the motor freewheels."
)
pdf.ln(2)

pdf.code_block("STEPPER INVERT X|Y|Z|A, 0|1")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Sets the direction-invert flag for one axis, the same setting as the dir_invert "
    "argument of STEPPER AXIS, so the sense of an axis can be corrected without "
    "reconfiguring it. Takes effect on the next move."
)
pdf.ln(2)

pdf.code_block("STEPPER RESET")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Returns all four axes to their power-on defaults and turns the spindle off. Axis "
    "configuration, the spindle pin and the E-STOP pin are all cleared, and any latched "
    "E-STOP trip is released, so the axes must be configured again with STEPPER AXIS "
    "before motion. Moves still in the buffer are dropped, and motion is disarmed: give "
    "STEPPER RUN again.\n"
    "Unlike STEPPER CLOSE this leaves the subsystem initialised - it is a configuration "
    "reset, not a shutdown."
)
pdf.ln(5)

# 3. Motion Control
pdf.chapter_title('3.', 'Motion Control')

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '3.1 G-Code Execution', 0, 1)
pdf.code_block("STEPPER GC <gcode> [words...]")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Executes a standard G-code command string.\n"
    "Supported codes: G0, G1, G2, G3, G4, G28, G61, G64, G90, G91, G92, M3, M5.\n"
    "Supported words: X, Y, Z, A, F, I, J, K, R, P.\n"
    "M3/M5 and G4 are buffered and executed in-order with motion blocks.\n"
    "G28 homes specified X/Y/Z axes (A axis is not homed). The A word is ignored on G2/G3 arcs.\n"
    "Feedrate semantics: combined XYZ+A moves use mm/min over the XYZ Euclidean distance with A as a slave axis. "
    "A-only moves (no XYZ change) treat F as deg/min over |dA|.\n"
    "A G2 or G3 arc runs at its feed rate along the arc, as a line does along the line. An arc is also held "
    "to 70% of sqrt(a x r), where a is the lowest acceleration of the X and Y axes (and of Z if the arc moves "
    "it) and r is the arc's radius, so that the axes can turn it, and to the lowest of those axes' maximum "
    "speeds: at 200 mm/s^2 an arc of radius 50 mm runs at up to 70 mm/s (F4200), whatever F asks for.\n"
    "Example: STEPPER GC G1 X10 Y5 F500\n"
    "Example: STEPPER GC G1 A90 F360"
)
pdf.ln(2)

pdf.code_block("STEPPER GS string$")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Executes a G-code command supplied as a string expression. Accepts any MMBasic string "
    "variable, literal, or expression and passes it to the same G-code parser as STEPPER GC.\n"
    "This is useful when G-code lines are constructed dynamically at runtime.\n"
    "Supported codes: G0, G1, G2, G3, G4, G28, G61, G64, G90, G91, G92, M3, M5.\n"
    "Supported words: X, Y, Z, A, F, I, J, K, R, P.\n"
    "Example: STEPPER GS \"G1 X\" + STR$(x_pos) + \" Y\" + STR$(y_pos) + \" F500\"\n"
    "Example: STEPPER GS gcode$"
)
pdf.ln(2)

pdf.code_block("STEPPER GCODE G0|G1|G2|G3|G4|G28|G61|G64|G90|G91|G92|M3|M5 [, X, x] [, Y, y] [, Z, z] [, A, a] [, F, feed] [, I, i] [, J, j] [, K, k] [, R, r] [, P, ms]")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5, 
    "Alternative syntax for adding motion commands to the buffer. "
    "All parameters must be comma separated. The A axis is rotary; A units are degrees and the A word is ignored on G2/G3 arcs.\n"
    "G4 uses P in milliseconds (for example: STEPPER GCODE G4, P, 500).\n"
    "Example: STEPPER GCODE G1, X, 10, Y, 5, F, 500\n"
    "Example: STEPPER GCODE G1, A, 90, F, 360"
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '3.2 Corner Blending (G61 / G64)', 0, 1)
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "G61 selects exact-stop mode: every move comes to a stop before the next one starts.\n"
    "G64, the default, selects continuous mode: consecutive moves are blended at their junctions, so that a path of short "
    "moves runs near the requested feed instead of stopping at every corner. Lines (G0/G1) and arcs (G2/G3) "
    "blend with each other: an arc records the directions it starts and ends in. The speed through a "
    "junction follows Grbl's junction-deviation formula (deviation 0.05 mm, which takes cos of half the turn: "
    "a gentle corner is taken fast and a sharp one slowly), and is also held to what the previous move can "
    "reach and what the next move can stop from.\n"
    "For example, at 500 mm/s^2 a 20 mm circle drawn as 36 short G2 arcs runs at 97% of the feed at F1200 "
    "and 72% at F3000 with G64, and drawn as 36 G1 chords at 97% and 80%."
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '3.3 Positions and Steps', 0, 1)
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Each move's step counts are the difference between the rounded absolute positions of its start and end "
    "(to the nearest step), for lines as for arcs, so a series of moves - absolute (G90) or relative (G91) - "
    "never drifts: ten G91 moves of 0.4358 mm at 80 steps/mm end on step 349, the nearest to 4.358 mm."
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '3.4 Homing (G28)', 0, 1)
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "G28 homes the X, Y and Z axes named (all the configured ones if none is named) to their minimum limit "
    "switches, which must be configured with STEPPER HWLIMITS. Each axis makes a fast approach at 50% of its "
    "maximum speed, pauses 250 ms, then backs off slowly (5%) until the debounced switch clears, by "
    "home_backoff_mm. The hardware position is then zero and the G92 offsets are cleared. The A axis is not "
    "homed.\n"
    "G28 drives the steps itself, not through the timer: its STEP pulses are 10 us long with 10 us of DIR "
    "set-up before the first. If a switch is not reached G28 stops with "
    "'Homing failed - limit not reached'. The position is then unknown, as the axes have moved: give G28 again, "
    "or STEPPER POSITION."
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '3.5 Manual Positioning', 0, 1)
pdf.code_block("STEPPER POSITION HOME")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5, "Sets all axes to position 0 and clears G92 offsets.")
pdf.ln(2)

pdf.code_block("STEPPER POSITION axis, position")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5, "Sets the current position of an axis (X/Y/Z in mm; A in degrees) to the specified value. Moves already in the buffer keep their length, so they end as much further on as the position was changed; they were checked against STEPPER LIMITS when they were given.")
pdf.ln(5)

# 4. Advanced Features
pdf.chapter_title('4.', 'Advanced Features')

pdf.code_block("STEPPER SCURVE 0|1")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5, "Enables (1) or disables (0) S-curve acceleration profiling for smoother motion.")
pdf.ln(2)

pdf.code_block("STEPPER JERK value")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5, "Sets the jerk limit in mm/s^3 for S-curve planning.")
pdf.ln(2)

pdf.code_block("STEPPER SPINDLE pin [,invert]")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5, "Configures a spindle control pin used by buffered M3/M5 commands. Pin must not conflict with AXIS/HWLIMITS/E-STOP pins. With invert = 1 the output is active-low. It starts off (at its inactive level, whichever the polarity) until an M3.")
pdf.ln(2)

pdf.code_block("STEPPER ARC\nSTEPPER ARC tolerance [, angle_deg [, max_segments]]")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Controls how G2/G3 arcs are broken into line segments. With no arguments the "
    "current settings are printed.\n"
    "'tolerance' is the maximum chord deviation in mm - the furthest the straight "
    "segment is allowed to stray from the true arc. Smaller values give a smoother arc "
    "and more segments. It must be greater than zero, and it is the same value that "
    "STEPPER INIT takes as its first argument.\n"
    "'angle_deg' caps the angular step of a single segment (clamped to 180 degrees), and "
    "'max_segments' caps the number of segments one arc may generate, which bounds the "
    "work a single G2/G3 can queue.\n"
    "Arguments are positional and come in pairs with their separators, so give either "
    "one, two or three values."
)
pdf.ln(5)

# 5. System Management
pdf.chapter_title('5.', 'System Management')

pdf.code_block("STEPPER RUN [,0|1]")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Arms the system and begins executing buffered commands.\n"
    "Optional mode argument controls behavior when the queue drains:\n"
    "- 0 (default): remain armed with drivers enabled while idle. The driver continues "
    "to apply its programmed standstill / hold current (for example, IHOLD on a TMC2209 "
    "configured via TMC22xx). Use this mode when the load could shift, drift, or back-drive "
    "if torque is removed.\n"
    "- 1: when idle and no buffered work remains, drivers are disabled and then re-enabled "
    "automatically when new queued work arrives. With the enable pin de-asserted, current "
    "drops to zero - the motor freewheels and the driver runs cool, but holding torque is lost. "
    "Use this mode for axes that can sit unpowered between moves (rotary tool changers, indexers, "
    "demo rigs)."
)
pdf.ln(2)

pdf.code_block("STEPPER CLEAR")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5, "Clears the G-code buffer (only when motion is idle).")
pdf.ln(2)

pdf.code_block("STEPPER STATUS [#nbr]")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5, "Displays detailed system status, including axis positions, buffer state, and configuration (including auto-disable-on-idle mode). STEPPER STATUS #nbr sends it to the serial port or file opened as 'nbr'.")
pdf.ln(2)

pdf.code_block("STEPPER BUFFER")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Prints the state of the G-code queue and of the move the ISR is executing: blocks "
    "held against buffer capacity, the count of blocks executed so far, the ISR tick "
    "count, and the current move's phase, step rate, cruise and exit rates and steps "
    "remaining.\n"
    "Where STEPPER STATUS reports the machine, this reports the pipeline - it is the "
    "command to use when motion stalls or stutters and you need to see whether the "
    "buffer is starving."
)
pdf.ln(2)

pdf.code_block("STEPPER RECOVER")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Returns the system to a safe idle state after a fault: motion is disarmed and the "
    "G-code buffer is cleared, and the command confirms with 'Stepper recovered - "
    "disarmed, buffer cleared'.\n"
    "Axis configuration is kept, so this is the normal way back after an E-STOP or a "
    "limit trip - use STEPPER RUN to arm again."
)
pdf.ln(2)

pdf.code_block("STEPPER CLOSE")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5, "Shuts down the stepper subsystem, releases resources, and deconfigures stepper-owned GPIO pins.")

pdf.ln(2)
pdf.code_block("PEEK(STEPPER X)\nPEEK(STEPPER Y)\nPEEK(STEPPER Z)\nPEEK(STEPPER A)\nPEEK(STEPPER ACTIVE)\nPEEK(STEPPER STATUS)\nPEEK(STEPPER BUFFER)")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Returns current workspace axis position in mm (X/Y/Z) or degrees (A), or active state "
    "(ACTIVE returns 1 when stepper is actively processing queued work, 0 when idle, "
    "or -1 if the stepper subsystem has not been initialized).\n"
    "STATUS returns a bitmap of safety and coordinate state:\n"
    "- bit0: X_MIN limit asserted\n"
    "- bit1: X_MAX limit asserted\n"
    "- bit2: Y_MIN limit asserted\n"
    "- bit3: Y_MAX limit asserted\n"
    "- bit4: Z_MIN limit asserted\n"
    "- bit5: Z_MAX limit asserted\n"
    "- bit6: E-STOP asserted\n"
    "- bit7: position known (machine coordinates established).\n"
    "BUFFER returns the number of free slots in the G-code circular buffer. "
    "This can be used to throttle G-code submission and avoid overflowing the buffer."
)
pdf.ln(2)
pdf.code_block("MM.CODE")
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "The number of free slots in the G-code buffer, as PEEK(STEPPER BUFFER) gives it. A program can check it "
    "before STEPPER GCODE to avoid the error 'G-code buffer full', eg: DO WHILE MM.CODE = 0 : LOOP."
)

pdf.ln(5)
pdf.chapter_title('6.', 'Rotary A Axis')
pdf.chapter_body(
    "The A axis is an optional fourth axis intended for rotary motion (degrees). It runs as a slave axis "
    "of the same Bresenham planner as X/Y/Z, but with rotary semantics:\n"
    "- Units are degrees. steps_per_unit is steps/degree; max velocity input is deg/min (stored as deg/s); "
    "max acceleration is deg/s^2.\n"
    "- The A axis has no soft limits, no homing (G28 ignores A), and no hardware limit switch input. "
    "It is therefore not subject to STEPPER LIMITS or STEPPER HWLIMITS.\n"
    "- For combined moves with XYZ, A travels alongside as a slave; the F word is mm/min over the XYZ "
    "Euclidean distance and A is clamped against its max velocity if it would otherwise exceed it.\n"
    "- For A-only moves (no change in X, Y, or Z), the F word is treated as deg/min over |dA|.\n"
    "- The A word is ignored on G2/G3 arc commands.\n"
    "- G92 A<value> is supported and sets the A workspace offset."
)

pdf.ln(5)

# 7. TMC22xx Driver Configuration
pdf.chapter_title('7.', 'TMC22xx Driver Configuration')
pdf.chapter_body(
    "The TMC22xx command configures a Trinamic TMC2208 or TMC2209 stepper motor driver over its single-wire "
    "UART interface. It is a one-shot initialisation command: it writes five configuration registers to the "
    "driver and returns. The driver retains its configuration until power is removed or the command is "
    "re-issued. The TMC22xx command is independent of the STEPPER subsystem and may be called before or "
    "after STEPPER INIT."
)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '7.1 Syntax', 0, 1)
pdf.code_block(
    "TMC22xx tx_pin, chip_type, slave_addr, i_run_mA, i_hold_pct, microsteps [, r_sense_ohm [, stealthchop]]\n"
    "TMC22xx SGTHRS slave_addr, value\n"
    "TMC22xx TCOOLTHRS slave_addr, value\n"
    "TMC22xx CLOSE"
)
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Parameters:\n"
    "- tx_pin: GPIO pin number connected via a 1 k-ohm resistor to the PDN_UART pin of the driver module. "
    "The pin is driven as a bit-banged UART transmitter at 115200 baud and is reserved until TMC22xx CLOSE "
    "is called. Interrupts are off while each 8-byte datagram is sent (about 0.7 ms), which holds the "
    "stepper's timer off too, so set the drivers up while the axes are stationary.\n"
    "- chip_type: Driver chip model - either 2208 (TMC2208) or 2209 (TMC2209).\n"
    "- slave_addr: UART slave address. Must be 0 for the TMC2208. For the TMC2209, may be 0, 1, 2, or 3 "
    "to match the MS1/MS2 pin strapping on the module.\n"
    "- i_run_mA: RMS run current in milliamps (0.0 to 2000.0). The driver's current-scale register (CS) is "
    "computed from this value and r_sense_ohm.\n"
    "- i_hold_pct: Holding current as a percentage of the run current (0 to 100). The motor is held at "
    "this fraction of i_run_mA when idle after the TPOWERDOWN delay expires.\n"
    "- microsteps: Microstep resolution. Must be one of: 1, 2, 4, 8, 16, 32, 64, 128, or 256. "
    "Interpolation to 256 microsteps is always enabled in hardware.\n"
    "- r_sense_ohm: (Optional) Sense resistor value in ohms (0.08 to 0.2). Defaults to 0.11, which is "
    "correct for most common breakout modules.\n"
    "- stealthchop: (Optional) 1 (default) to enable StealthChop2 (quiet, constant-current PWM mode). "
    "0 to use SpreadCycle (high-performance chopper, louder).\n\n"
    "TMC22xx CLOSE releases the tx_pin reservation."
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '7.2 Hardware Notes', 0, 1)
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "The TMC2208 and TMC2209 PDN_UART pin is open-drain and must be pulled up to VIO (3.3 V). "
    "Connect the PicoMite GPIO pin to PDN_UART through a 1 k-ohm series resistor to limit current "
    "when the pin drives low. Most commercial breakout modules include the pull-up resistor.\n\n"
    "For the TMC2209, the UART slave address (0-3) is set by the MS1 and MS2 strapping pins on the "
    "module. When multiple TMC2209 drivers share a single UART line, each must be given a unique "
    "address and the same tx_pin may be wired to all modules. Only the addressed device responds.\n\n"
    "The TMC2208 has a fixed hardware slave address of 0 and does not support multi-drop addressing."
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '7.3 Configured Registers', 0, 1)
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "TMC22xx writes five registers in sequence with a 200 us inter-frame gap:\n"
    "- GCONF (0x00): enables PDN_UART mode, register-based microstep selection, and microstep "
    "filter; selects StealthChop2 or SpreadCycle chopper.\n"
    "- IHOLD_IRUN (0x10): sets hold current CS, run current CS, and a power-down delay of 8 "
    "clock cycles.\n"
    "- TPOWERDOWN (0x11): sets the power-down delay to 20 (approx. 327 ms at 12 MHz internal "
    "clock) before the hold current takes effect.\n"
    "- CHOPCONF (0x6C): sets chopper timing (TOFF=3, HSTRT=5, HEND=2, TBL=2), vsense flag, "
    "MRES for the requested microstep count, and enables 256-step interpolation.\n"
    "- PWMCONF (0x70): configures the StealthChop2 PWM parameters with automatic scaling and "
    "gradient adjustment (PWM_OFS=36, PWM_GRAD=14, pwm_autoscale=1, pwm_autograd=1)."
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '7.4 StallGuard / CoolStep Tuning (TMC2209)', 0, 1)
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Two runtime subcommands write the StallGuard4 / CoolStep threshold registers "
    "used for sensorless homing and load-aware current control. They send a single "
    "UART datagram to the addressed driver and require a prior TMC22xx init to have "
    "claimed the TX pin.\n\n"
    "TMC22xx SGTHRS slave_addr, value\n"
    "- slave_addr: 0 to 3 (TMC2209 multi-drop address). For TMC2208, only 0 is valid.\n"
    "- value: 0 to 255. Stall detection threshold for StallGuard4. Lower values are "
    "more sensitive (fire on lighter loads). Tune empirically against the mechanics; "
    "good starting values are 100-150 for typical CNC axes. TMC2209 only.\n\n"
    "TMC22xx TCOOLTHRS slave_addr, value\n"
    "- slave_addr: 0 to 3 (TMC2209) or 0 (TMC2208).\n"
    "- value: 0 to 1048575 (20-bit). Lower-velocity threshold expressed in TSTEP units. "
    "StallGuard4 fires only while TSTEP <= TCOOLTHRS, i.e. while the motor is moving "
    "fast enough. A value of 0 disables StallGuard. CoolStep also activates at and "
    "above this speed.\n\n"
    "Both subcommands are write-only; reading SG_RESULT for live tuning would require "
    "a UART receiver, which is not implemented."
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '7.5 Examples', 0, 1)
pdf.code_block(
    "' Configure a TMC2209 on GPIO 16, slave address 0,\n"
    "' 800 mA run, 30% hold, 16 microsteps, default r_sense:\n"
    "TMC22xx 16, 2209, 0, 800, 30, 16\n"
    "\n"
    "' TMC2208 with SpreadCycle and a 0.15 ohm sense resistor:\n"
    "TMC22xx 16, 2208, 0, 600, 50, 32, 0.15, 0\n"
    "\n"
    "' Two TMC2209 drivers on the same wire, addresses 0 and 1:\n"
    "TMC22xx 16, 2209, 0, 1000, 25, 16\n"
    "TMC22xx 16, 2209, 1, 1000, 25, 16\n"
    "\n"
    "' Set StallGuard4 sensitivity and enable it for speeds above the\n"
    "' equivalent of TSTEP <= 200 (i.e. fast moves):\n"
    "TMC22xx TCOOLTHRS 0, 200\n"
    "TMC22xx SGTHRS 0, 120\n"
    "\n"
    "' Disable StallGuard4 again:\n"
    "TMC22xx TCOOLTHRS 0, 0\n"
    "\n"
    "' Release the pin when done:\n"
    "TMC22xx CLOSE"
)

pdf.ln(5)

# 8. Sensorless Homing
pdf.chapter_title('8.', 'Sensorless Homing (TMC2209)')
pdf.chapter_body(
    "The TMC2209 can detect a stall by monitoring back-EMF (StallGuard4). When a stall is "
    "detected the chip drives its DIAG pin HIGH. With suitable wiring and configuration this "
    "can be used in place of physical limit switches for homing - no extra mechanical parts, "
    "no debounce noise, and the home reference is set by the mechanical stop itself.\n\n"
    "PicoMite supports this without any sensorless-specific code: the existing G28 homing "
    "and ISR limit-trip path are reused, with DIAG simply wired to the limit input pin. "
    "The active-high invert option on STEPPER HWLIMITS handles the polarity difference."
)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '8.1 Wiring', 0, 1)
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "Per axis being homed sensorlessly:\n"
    "- TMC2209 DIAG pin -> a free PicoMite GPIO. No series resistor needed; DIAG is push-pull.\n"
    "- TMC2209 PDN_UART pin -> PicoMite TX GPIO (via 1 k-ohm series resistor) for the existing "
    "TMC22xx command. The same TX pin can drive multiple drivers on different slave addresses.\n"
    "- TMC2209 ENN tied low (or to a dedicated enable GPIO controlled via STEPPER AXIS).\n\n"
    "The DIAG pin replaces the limit switch wire entirely. There is no mechanical switch."
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '8.2 Configuration', 0, 1)
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "1. Configure the driver itself with TMC22xx (StealthChop must be enabled - it is by default).\n"
    "2. Register the DIAG pins as limit pins with STEPPER HWLIMITS, using the invert_mask to mark "
    "them as active-high. For three sensorless minimum-end homes:\n\n"
    "   STEPPER HWLIMITS x_diag, y_diag, z_diag, 0, 0, 0, 7\n\n"
    "3. Tune StallGuard. SGTHRS controls sensitivity (0-255, lower = more sensitive). TCOOLTHRS "
    "is a velocity gate: StallGuard4 only fires while TSTEP <= TCOOLTHRS, so the homing speed "
    "must be fast enough for the chosen TCOOLTHRS. 200 is a reasonable starting point."
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '8.3 The arming pattern', 0, 1)
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "StallGuard must be armed only during homing. If it is left enabled during normal cutting, "
    "any high-load move - heavy cut, sharp deceleration into a hard part, even a high-jerk "
    "corner - will fire DIAG and look exactly like a limit-switch trip to the firmware. The "
    "current move is aborted, drivers disabled, position marked unknown.\n\n"
    "The pattern is therefore to arm StallGuard immediately before G28 and disarm it afterwards. "
    "Disarming is a single-register write of TCOOLTHRS=0, which gates StallGuard off."
)
pdf.code_block(
    "' One-time setup (typically in startup):\n"
    "TMC22xx GP5, 2209, 0, 800, 30, 16     ' driver init\n"
    "STEPPER INIT\n"
    "STEPPER AXIS X, ...\n"
    "STEPPER AXIS Y, ...\n"
    "STEPPER AXIS Z, ...\n"
    "STEPPER HWLIMITS GP10, GP11, GP12, 0, 0, 0, 7  ' DIAG inputs, all active-high\n"
    "STEPPER RUN\n"
    "\n"
    "' Each home cycle:\n"
    "TMC22xx TCOOLTHRS 0, 200             ' arm StallGuard for slave 0\n"
    "TMC22xx SGTHRS 0, 120                ' set sensitivity (tune empirically)\n"
    "STEPPER GC G28                       ' run the homing cycle\n"
    "TMC22xx TCOOLTHRS 0, 0               ' disarm so normal moves can't trip"
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '8.4 Caveats', 0, 1)
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "- Minimum speed: StallGuard4 requires the motor to be moving above some minimum velocity "
    "(set by TCOOLTHRS). The G28 routine performs a fast approach followed by a slow refine "
    "pass; the slow pass will be below TCOOLTHRS and DIAG will not fire on it. In practice you "
    "either keep the refine fast enough by tightening SGTHRS, or accept the fast-approach hit "
    "as your home position and skip the refine.\n"
    "- StallGuard sensitivity is highly mechanics- and load-dependent. SGTHRS that works on a "
    "lightly-loaded axis will misfire when the carriage is heavier, and vice versa. Treat it as "
    "a per-axis tuning value, not a fixed constant.\n"
    "- StealthChop must remain enabled (it is the default for TMC22xx). SpreadCycle disables "
    "StallGuard4 on the TMC2209.\n"
    "- DIAG remains armed any time TCOOLTHRS is non-zero. The arming pattern above keeps that "
    "window confined to the homing cycle. If you intentionally want DIAG-as-collision-detection "
    "during normal moves, you can leave it armed - just be ready for false trips on heavy cuts.\n"
    "- Sensorless homing is a TMC2209 feature only. The TMC2208 does not implement StallGuard."
)
pdf.ln(2)

pdf.set_font('Helvetica', 'B', 11)
pdf.cell(0, 10, '8.5 What actually drives DIAG', 0, 1)
pdf.set_font('Helvetica', '', 11)
pdf.multi_cell(0, 5,
    "DIAG itself is always physically active - it cannot be disabled. The pin is the OR of two "
    "internal sources, only one of which is gated by the registers above:\n\n"
    "1. Driver fault (always live). Overtemperature shutdown, overtemperature pre-warning, "
    "short to ground / supply, undervoltage, and similar fault conditions drive DIAG high "
    "regardless of SGTHRS or TCOOLTHRS. There is no way to suppress this.\n\n"
    "2. Stall (StallGuard4 - gated). For a stall to fire DIAG, both gates must be open at the "
    "same time:\n"
    "   - velocity gate: TSTEP <= TCOOLTHRS (the motor is moving fast enough), AND\n"
    "   - sensitivity gate: SG_RESULT < 2 * SGTHRS.\n"
    "   After driver init both registers default to 0. With TCOOLTHRS = 0 the velocity gate "
    "is closed (TSTEP <= 0 is never true), so the stall path cannot fire. With SGTHRS = 0 "
    "the sensitivity comparison can never succeed either. Either zero is sufficient to suppress "
    "stall reporting.\n\n"
    "Implication: leaving DIAG wired to a HWLIMITS input permanently is safe. Between homing "
    "cycles, set TCOOLTHRS = 0 and the stall path is off. A real driver fault during normal "
    "motion will still drive DIAG high, which the firmware then treats as a limit-switch trip - "
    "motion halts, drivers disable, position is marked unknown. That is the desired response to "
    "a hardware fault, so the coupling is intentional rather than something to work around.\n\n"
    "There is no need to clear SGTHRS when disarming. Setting TCOOLTHRS to 0 alone is enough."
)

pdf.output("docs/Stepper_Reference.pdf")
