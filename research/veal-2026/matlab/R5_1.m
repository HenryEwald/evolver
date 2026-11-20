% Steady model evidence; human gates remain pending.
root = ev_project_root(mfilename('fullpath'));
inputs = ev_read_inputs('R5.1', root);
result = chapter5_steady(inputs,root);
ev_write_result('R5.1',result,'matlab/R5_1.m',root);
