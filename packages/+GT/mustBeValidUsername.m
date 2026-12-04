function mustBeValidUsername(x)
    % Argument validation function to check whether a target username is a shell-safe character vector.
    if (~ischar(x) || (~isvector(x) && ~isempty(x)))
        error('SSHValidator:invalidUsername', 'Target username must be a character vector.');
    end
    if (isempty(x))
        return;
    end
    if (isempty(regexp(x, '^[A-Za-z0-9_][A-Za-z0-9_.+-]*$', 'once')))
        error('SSHValidator:invalidUsername', 'Target username may contain only letters, numbers, underscore, dot, plus, and hyphen.');
    end
end
