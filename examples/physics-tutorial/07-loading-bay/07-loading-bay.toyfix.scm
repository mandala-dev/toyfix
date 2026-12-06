(import (scheme base) (scheme comparator) (scheme hash-table))

(define settings (make-hash-table (make-comparator string? string=? #f string-hash)))
(hash-table-set! settings "running" #t "counter" 0)

(toyfix-on! 'key-down
  (lambda (key)
    (if (string=? key "F10")
        (hash-table-set! settings "running"
          (not (hash-table-ref/default settings "running" #f))))))

(toyfix-on! 'update
  (lambda (seconds)
    (let ((counter (hash-table-ref/default settings "counter" 0)))
      (if (hash-table-ref/default settings "running" #f)
          (hash-table-set! settings "counter" (+ counter 1)))
      (hash-table-ref/default settings "counter" 0))))
