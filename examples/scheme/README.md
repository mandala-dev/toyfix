# Scheme example 01

Open [example_01.toyfix](example_01.toyfix) in a Scheme-enabled ToyFix build.
The [Scheme sidecar](example_01.toyfix.scm) displays the latest Interactive
lifecycle transition in the window title.

| Action | Scheme title text |
| --- | --- |
| Open the scene | Editing. F5 starts Interactive. |
| Press F5 | Interactive entered |
| Press F7 during Interactive | Interactive restarted |
| Press Esc during Interactive | Interactive exited |

`interactive-start` passes the string `"enter"` or `"restart"`.
`interactive-stop` passes `"exit"` when returning to edit mode. The script's
`update` callback returns the latest message for the title. Edit the
sidecar and save to reload it.
