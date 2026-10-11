python
import ast
with open('planning/fluid/validation/R7-fixes/task63c/free-write.py') as source:
    ast.parse(source.read())
print('Python helper syntax PASS; no inferior launched')
end
