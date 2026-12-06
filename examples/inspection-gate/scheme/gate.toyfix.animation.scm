'((version 1)
  (clips
    (raise
      (owner "Barrier")
      (easing smooth)
      (from_current true)
      (0   (translate (values 0 0 0)))
      (600 (translate (values 0 1.45 0))))
    (lower
      (owner "Barrier")
      (easing smooth)
      (from_current true)
      (0   (translate (values 0 1.45 0)))
      (600 (translate (values 0 0 0))))))
