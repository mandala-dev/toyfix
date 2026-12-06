; Outer Z, middle Y, inner X. Only start a maneuver from a settled pose.
(define phase 'ready)
(define (settled?) (or (eq? phase 'ready) (eq? phase 'locked)))
(define (pair z-clip x-clip)
  (play-clip 'Outer_Z z-clip)
  (play-clip 'Inner_X x-clip))

(on! '(start) (lambda () (set! phase 'ready)))
(on! '(signal lock)
  (lambda ()
    (when (eq? phase 'ready)
      (set! phase 'locking)
      (play-clip 'Middle_Y 'lock))))
(on! '(finished Middle_Y lock) (lambda () (set! phase 'locked)))

; Equal positive Z and X cancel at Y = +90 degrees. Try this before and after recovery.
(define after-probe 'ready)
(on! '(signal probe)
  (lambda ()
    (when (settled?)
      (set! after-probe phase)
      (set! phase 'probing)
      (pair 'probe_z 'probe_x))))
(on! '(finished Inner_X probe_x) (lambda () (set! phase after-probe)))

; First re-index both coincident axes while the payload stays still.
; Then back out the middle ring and return the other two to their home angles.
(on! '(signal recover)
  (lambda ()
    (when (eq? phase 'locked)
      (set! phase 'recovering)
      (pair 'index_z 'index_x))))
(on! '(finished Inner_X index_x) (lambda () (play-clip 'Middle_Y 'unpitch)))
(on! '(finished Middle_Y unpitch) (lambda () (pair 'home_z 'home_x)))
(on! '(finished Inner_X home_x) (lambda () (set! phase 'ready)))

(on! '(key-down L) (lambda () (emit 'signal 'lock)))
(on! '(key-down T) (lambda () (emit 'signal 'probe)))
(on! '(key-down U) (lambda () (emit 'signal 'recover)))
(on! '(pressed Middle_Y) (lambda () (emit 'signal 'lock)))
(on! '(pressed Pointer) (lambda () (emit 'signal 'probe)))
(on! '(pressed Outer_Z) (lambda () (emit 'signal 'recover)))

; A repeatable tracking shot. The beacon has its own world-space pivot.
(define after-track 'ready)
(on! '(signal track)
  (lambda ()
    (when (settled?)
      (set! after-track phase)
      (set! phase 'tracking)
      (play-clip 'Target_Pivot 'beacon_pass)
      (play-clip 'Inner_X 'camera_pan))))
(on! '(finished Inner_X camera_pan) (lambda () (set! phase after-track)))
(on! '(key-down G) (lambda () (emit 'signal 'track)))
(on! '(pressed Beacon) (lambda () (emit 'signal 'track)))

; Two takes of the same sweep. For beacon angle t, the desired payload pose
; is Rx(t) Ry(88 degrees). The lens looks along local +Y, so Ry sets roll.
; The three shot clips contain its Z-Y-X decomposition, sampled every degree.
(define (shoot take outer-clip)
  (set! phase take)
  (pair outer-clip 'shot_inner)
  (play-clip 'Middle_Y 'shot_pitch)
  (play-clip 'Target_Pivot 'shot_subject))

(on! '(signal double-take)
  (lambda ()
    (when (eq? phase 'ready)
      (shoot 'clean-take 'shot_outer))))
(on! '(finished Target_Pivot shot_subject)
  (lambda ()
    (if (eq? phase 'clean-take)
        (shoot 'late-take 'shot_outer_late)
        (set! phase 'ready))))
(on! '(key-down D) (lambda () (emit 'signal 'double-take)))
(on! '(pressed Tracking_Grid) (lambda () (emit 'signal 'double-take)))
