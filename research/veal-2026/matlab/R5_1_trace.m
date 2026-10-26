% Advisory digitization of the unique purple R0=0.66667in curve in Fig5.6.
root=ev_project_root(mfilename('fullpath'));
calibration=struct();
calibration.x=struct('pixels',[58 426;726 426],'values',[0 100],'unit','in');
calibration.y=struct('pixels',[58 426;58 43],'values',[0 7],'unit','in');
options=struct('root',root,'outDir','figures/R5.1/trace-purple', ...
 'color',[146 47 214],'tolerance',30,'xRange',[1 106],'columnStep',2);
trace=digitize_curve('figures/R5.1/published.png',calibration,options); %#ok<NASGU>
% No approval or curve-error statistic is computed here.
