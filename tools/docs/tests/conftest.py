import os
import sys

# The generator's modules live one level up; tests import them directly, as the scripts do.
sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))
sys.path.insert(0, os.path.dirname(__file__))
