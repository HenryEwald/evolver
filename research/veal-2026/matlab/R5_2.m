% Steady model evidence; human gates remain pending.
root = ev_project_root(mfilename('fullpath'));
inputs = ev_read_inputs('R5.2', root);
result = chapter5_steady(inputs,root);
ev_write_result('R5.2',result,'matlab/R5_2.m',root);
