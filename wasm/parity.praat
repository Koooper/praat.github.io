Create Sound from formula: "tone", 1, 0, 0.8, 22050, "0.25*sin(2*pi*220*x)+0.05*sin(2*pi*440*x)"
s = selected ("Sound")
duration = Get total duration
To Pitch: 0, 75, 600
pitch = Get mean: 0, 0, "Hertz"
selectObject: s
To Intensity: 75, 0, "yes"
intensity = Get mean: 0, 0, "energy"
selectObject: s
To Spectrum: "yes"
bins = Get number of bins
selectObject: s
To TextGrid: "words", ""
Insert boundary: 1, 0.4
Set interval text: 1, 2, "ə"
label$ = Get label of interval: 1, 2
writeInfoLine: praatVersion$, " ", duration, " ", pitch, " ", intensity, " ", bins, " ", label$
