(import (scheme base))
(define state "Editing. F5 starts Interactive.")

(toyfix-on! 'interactive-start
  (lambda (reason)
    (set! state (if (string=? reason "restart")
                    "Interactive restarted"
                    "Interactive entered"))))

(toyfix-on! 'interactive-stop
  (lambda (reason)
    (set! state "Interactive exited")))

(toyfix-on! 'update
  (lambda (seconds) state))
