import logging

# Keep expected warnings out of the test output. Tests that check logs still see them.
logging.getLogger("milo.intelligence").addHandler(logging.NullHandler())
