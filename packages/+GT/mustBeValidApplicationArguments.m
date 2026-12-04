function mustBeValidApplicationArguments(x)
    % Argument validation function for application arguments passed through the Windows command shell.
    if (~ischar(x) || (~isvector(x) && ~isempty(x)))
        error('CommandValidator:invalidApplicationArguments', 'Application arguments must be a character vector.');
    end
    if (contains(x, '%') || contains(x, '!') || any(x == char(0)))
        error('CommandValidator:invalidApplicationArguments', 'Application arguments may not contain percent, exclamation, or null characters.');
    end
end
