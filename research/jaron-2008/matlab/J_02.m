% J-02: minimum-plug energy line (Eqs. 2-4); shares J_01.m with the target switched.
target_override = 'J-02';
run(fullfile(fileparts(mfilename('fullpath')), 'J_01.m'));
clear target_override
