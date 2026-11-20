% Advisory traces; human approval is required before any error metrics.
root = ev_project_root(mfilename('fullpath'));
inputs = ev_read_inputs('R4.1-trace', root);
for k = 1:numel(inputs.figures)
    figureInput = inputs.figures(k);
    options = struct('root',root,'outDir',figureInput.outDir, ...
        'color',figureInput.color,'tolerance',figureInput.tolerance, ...
        'columnStep',figureInput.columnStep,'xRange',figureInput.xRange);
    trace = digitize_curve(figureInput.image,figureInput.calibration,options);
    fprintf('Figure %s: %d advisory trace points; approval pending\n', ...
        figureInput.label,height(trace));
end
