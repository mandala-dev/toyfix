# ToyFix FAQ

## Why make another 3D modelling tool?

I wanted a small editor for the moment you wonder what a scene would look like in motion. Drop in a box, give it a shove, record where it lands, then cut to a second camera. You can do all of that in the same viewport and scrub the result on one timeline. Keeping that loop short guides what I add to ToyFix.

## What does the non-profit commitment mean?

I build ToyFix as a non-profit project. I want people to be able to make things with it, see how it works, and change it for their own experiments. The Linux and Windows releases are free to download. I release ToyFix’s original code under the MIT license. Bundled artwork and other third-party assets carry their own terms.

## Will ToyFix run on the computer I already have?

I developed ToyFix on a second-hand commodity PC with Intel HD Graphics 530. I aim to keep ToyFix usable on commodity hardware. The desktop release targets ordinary x86-64 Linux and Windows machines with a graphics driver that supports OpenGL ES 3.0. Try the bundled chair scene to see how the viewport feels on your machine. Scene complexity, shader choice, and render resolution all affect performance.

## How does ToyFix compare with Blender?

Blender is a broad 3D creation suite. ToyFix concentrates on building small scenes, animating objects, and experimenting with physics. If you already model in Blender, the ToyFix exporter brings across meshes, rigid object motion, and the active camera. Skinned characters and complex material graphs are good reasons to keep a shot in Blender.

## Why are you using AI for programming?

OpenAI Codex made it possible for me to build ToyFix as a solo developer. I draw on 25 years of graphics programming experience to decide which features belong in the editor, how they work, how they are implemented, and how ToyFix looks and feels. I describe the behavior I want to Codex, review the code it writes, and try each change in the editor before deciding what to keep.

## Does this produce those stupid AI clips that all look alike?

It depends on how much you hand over to AI. Even if you let it make the whole clip, it’s working with ToyFix’s meshes, physics, and camera controls, so the result can look quite different from what you get out of a mass-market AI video tool. Still, I’d strongly encourage you to do your own thing. Be the modeller, animator, or director wherever it matters to you. I use AI to write code, inspect scenes, build test scenes, and put together preview takes.

When you make a clip, you decide how it looks and feels. Take the zombie watching the conveyor. The joke depends on where you put the camera and how long you let that stare go on. That’s why ToyFix lets you move individual vertices, change a material, and shift a camera cut by a single frame. You can keep editing until the shot feels right to you. You have the final say, and the finished clip is your responsibility.

## Do I need to write code or use an AI assistant?

Both are entirely optional. Everything can be done with the UI using keyboard, mouse and touch.
