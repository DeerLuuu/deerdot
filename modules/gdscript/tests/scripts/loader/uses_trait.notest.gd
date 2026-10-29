# T01: a consumer of a trait declared in another script. It is loaded first by
# the test, so the declaration has to be parsed through the "uses" dependency.

extends RefCounted

uses LoadOrderTrait
