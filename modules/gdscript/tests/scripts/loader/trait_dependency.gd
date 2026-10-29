# T01: a cross-file trait must resolve when its consumer is loaded first. In a
# fresh process no script declaring the trait has been parsed yet, so the
# consumer's "uses" dependency has to parse the declaring script first.

func test():
	@warning_ignore("unsafe_method_access")
	var consumer_script = load("res://loader/uses_trait.notest.gd")
	print(consumer_script != null)
	@warning_ignore("unsafe_method_access")
	var consumer = consumer_script.new()
	print(consumer.health)
