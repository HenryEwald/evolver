% Compare literal Eq5.3 perimeter with the retained total-corner hypothesis.
% New diagnostic IDs preserve all original target inputs/results/tables.
root=ev_project_root(mfilename('fullpath'));
for sourceTarget={'R5.1','R5.2','R5.3'}
    p=ev_read_inputs(sourceTarget{1},root);
    p.target=[sourceTarget{1} '-equation53'];
    p.perimeter_mode='equation53';
    p.interpretation{4}=['Diagnostic: keep k=8*(1-pi/4) before post per Eq5.9, ' ...
        'but use s=min(2R,R+h) on all segments literally per Eq5.3, with no additional count multiplier.'];
    p.interpretation{end+1}=['This diagnostic tests a second source interpretation. ' ...
        'All other physical inputs, geometry variants and tolerances are unchanged. ' ...
        'It is not a parameter fit, approved physical model or replacement target result.'];
    p.source_input=struct('path',['data/inputs/' sourceTarget{1} '.json'], ...
        'sha256',sourceHash(ev_project_path(root,['data/inputs/' sourceTarget{1} '.json'])));
    ev_write_json(ev_project_path(root,['data/inputs/' p.target '.json']),p,false);
    result=chapter5_steady(p,root);
    result.source_target=sourceTarget{1};
    result.execution_helpers=struct('path','matlab/chapter5_steady.m', ...
        'sha256',sourceHash(ev_project_path(root,'matlab/chapter5_steady.m')));
    ev_write_result(p.target,result,'matlab/R5_source_diagnostic.m',root);
end
function value=sourceHash(path)
digest=java.security.MessageDigest.getInstance('SHA-256');
digest.update(typecast(uint8(unicode2native(fileread(path),'UTF-8')),'int8'));
value=lower(reshape(dec2hex(typecast(digest.digest(),'uint8'),2).',1,[]));
end
