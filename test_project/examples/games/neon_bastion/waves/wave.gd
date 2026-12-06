extends Node
## One wave of Neon Bastion. Its children (creep_group.gd) enter in order;
## the game sends the waves (the children of Waves) one after another.

## The last wave (a titan): its own banner and warning.
@export var final := false
