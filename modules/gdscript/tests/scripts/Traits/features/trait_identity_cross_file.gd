# A cross-file trait whose short name this script also declares itself. A type
# test compares the full identity: a value that took the helper's trait is not
# this file's trait, even though both are named "Shared".

const Helper = preload("trait_identity_cross_file_helper.notest.gd")


trait Shared:
	var local_mark := 2


class Local:
	uses Shared


func test():
	print(Helper.HelperUser.new() is Shared)
	print(Local.new() is Shared)
