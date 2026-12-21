## ADDED Requirements

### Requirement: Display and context baseline on hardware
The T5500 recovery image SHALL report the active VBE mode and an empty context after boot.

#### Scenario: Display command after boot
- **WHEN** `/display` is entered at the first prompt
- **THEN** the output matches the recorded baseline `VBE 1024 x 768   BAR3`

#### Scenario: Context command after boot
- **WHEN** `/context` is entered before any model turn
- **THEN** Prompt 0, Generated 0 and Total 0 / 1024 are reported

### Requirement: Input editing across row boundaries
Typed input SHALL wrap at spaces, and backspace SHALL reflow input into the previous row.

#### Scenario: Backspace into previous word
- **WHEN** input crosses a row boundary and backspace removes characters back into the previous word
- **THEN** cursor alignment, scrolling and the right border remain correct

### Requirement: Long reply streaming
A reply longer than 64 tokens SHALL stream to completion with readable punctuation and a plotted decode chart.

#### Scenario: Reply longer than 64 tokens
- **WHEN** a prompt produces a reply longer than 64 tokens
- **THEN** the status changes READING, REPLYING, READY
- **AND** decode speed appears after the second output token
- **AND** the chart is near 38 percent at 1.5 tok/s

### Requirement: Automatic context restart
Near window capacity, the chat SHALL announce a fresh conversation and answer the next prompt.

#### Scenario: Follow up near capacity
- **WHEN** fewer than 64 answer slots remain after a new prompt
- **THEN** a visible notice announces a fresh conversation
- **AND** the next prompt is answered without the previous turns

#### Scenario: Manual reset
- **WHEN** `/reset` is entered
- **THEN** counters return to 0 and visible text is retained

### Requirement: VGA text fallback
The chat SHALL remain usable in VGA text mode.

#### Scenario: Shift held during disk loading
- **WHEN** a Shift key is held through disk loading
- **THEN** the VGA dashboard is used and a short chat completes

### Requirement: Punctuation rendering
Common typographic punctuation SHALL be shown as single ASCII approximations and each unsupported UTF-8 character as one question mark.

#### Scenario: Model reply with typographic punctuation
- **WHEN** a reply contains curly quotes, dashes, bullets or an unsupported character
- **THEN** each is drawn as one ASCII character, with one question mark per unsupported character
